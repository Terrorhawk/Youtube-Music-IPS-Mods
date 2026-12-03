// Settings helpers: explicit confirmation before any QR capability is redeemed.
@interface IPSScanner : UIViewController <AVCaptureMetadataOutputObjectsDelegate>
@property AVCaptureSession *capture;
@property AVCaptureVideoPreviewLayer *preview;
@property(weak) IPSSettingsController *settings;
@property BOOL handled;
@end
@implementation IPSScanner
- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor = UIColor.blackColor;
    self.title = IPSL(@"ui.scan_the_qr_from_ips_administration");
    self.navigationItem.leftBarButtonItem =
        [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemCancel
                                                      target:self
                                                      action:@selector(cancel)];
    [AVCaptureDevice
        requestAccessForMediaType:AVMediaTypeVideo
                completionHandler:^(BOOL granted) {
                  dispatch_async(dispatch_get_main_queue(), ^{
                    if (!granted) {
                        self.title = IPSL(@"ui.allow_camera_access_in_settings");
                        return;
                    }
                    self.capture = AVCaptureSession.new;
                    self.capture.sessionPreset = AVCaptureSessionPresetMedium;
                    AVCaptureDeviceInput *input = [AVCaptureDeviceInput
                        deviceInputWithDevice:[AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo]
                                        error:NULL];
                    AVCaptureMetadataOutput *output = AVCaptureMetadataOutput.new;
                    if (!input || ![self.capture canAddInput:input]) {
                        self.title = IPSL(@"ui.camera_unavailable");
                        return;
                    }
                    [self.capture addInput:input];
                    if (![self.capture canAddOutput:output])
                        return;
                    [self.capture addOutput:output];
                    [output setMetadataObjectsDelegate:self queue:dispatch_get_main_queue()];
                    output.metadataObjectTypes = @[ AVMetadataObjectTypeQRCode ];
                    self.preview = [AVCaptureVideoPreviewLayer layerWithSession:self.capture];
                    self.preview.videoGravity = AVLayerVideoGravityResizeAspectFill;
                    self.preview.frame = self.view.bounds;
                    [self.view.layer insertSublayer:self.preview atIndex:0];
                    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
                      [self.capture startRunning];
                    });
                  });
                }];
}
- (void)viewDidLayoutSubviews {
    [super viewDidLayoutSubviews];
    self.preview.frame = self.view.bounds;
}
- (void)viewDidDisappear:(BOOL)animated {
    [super viewDidDisappear:animated];
    [self.capture stopRunning];
}
- (void)cancel {
    [self.capture stopRunning];
    [self dismissViewControllerAnimated:YES completion:nil];
}
- (void)captureOutput:(AVCaptureOutput *)output
    didOutputMetadataObjects:(NSArray *)objects
              fromConnection:(AVCaptureConnection *)connection {
    if (self.handled)
        return;
    for (AVMetadataMachineReadableCodeObject *object in objects) {
        NSURL *url = [NSURL URLWithString:object.stringValue ?: @""];
        if (![url.scheme isEqual:@"https"] || !url.host.length || url.user || url.password || url.query ||
            ![url.path hasSuffix:@"/ips-pair"] || !IPSMatch(url.fragment, @"^[A-Za-z0-9_-]{43}$"))
            continue;
        self.handled = YES;
        [self.capture stopRunning];
        NSString *prefix = [url.path substringToIndex:url.path.length - 9];
        NSURLComponents *parts = [NSURLComponents componentsWithURL:url resolvingAgainstBaseURL:NO];
        parts.path = prefix;
        parts.fragment = nil;
        NSString *server = parts.URL.absoluteString;
        UIAlertController *alert =
            [UIAlertController alertControllerWithTitle:IPSL(@"ui.pair_with_this_system")
                                                message:server
                                         preferredStyle:UIAlertControllerStyleAlert];
        [alert addAction:[UIAlertAction actionWithTitle:IPSL(@"ui.cancel")
                                                  style:UIAlertActionStyleCancel
                                                handler:^(UIAlertAction *a) {
                                                  [self cancel];
                                                }]];
        [alert
            addAction:[UIAlertAction
                          actionWithTitle:IPSL(@"ui.pair")
                                    style:UIAlertActionStyleDefault
                                  handler:^(UIAlertAction *a) {
                                    NSMutableURLRequest *request = [NSMutableURLRequest
                                        requestWithURL:[NSURL
                                                           URLWithString:[server
                                                                             stringByAppendingString:
                                                                                 @"/api/ips/v1/pair/claim"]]];
                                    request.HTTPMethod = @"POST";
                                    request.timeoutInterval = 8;
                                    [request setValue:@"application/json" forHTTPHeaderField:@"Content-Type"];
                                    request.HTTPBody = [NSJSONSerialization dataWithJSONObject:@{
                                        @"code" : url.fragment,
                                        @"playerId" : IPSSetting(@"playerId")
                                    }
                                                                                       options:0
                                                                                         error:NULL];
                                    [[IPSSession
                                        dataTaskWithRequest:request
                                          completionHandler:^(NSData *data, NSURLResponse *response,
                                                              NSError *error) {
                                            id parsed =
                                                data.length < 16384 &&
                                                        [(NSHTTPURLResponse *)response statusCode] == 200
                                                    ? [NSJSONSerialization JSONObjectWithData:data
                                                                                      options:0
                                                                                        error:NULL]
                                                    : nil;
                                            dispatch_async(dispatch_get_main_queue(), ^{
                                              if (![parsed isKindOfClass:NSDictionary.class] ||
                                                  !IPSMatch(parsed[@"eventId"], @"^[A-Za-z0-9_-]{1,64}$") ||
                                                  ![parsed[@"token"] isKindOfClass:NSString.class] ||
                                                  [parsed[@"token"] length] < 24) {
                                                  self.title = IPSL(@"ui.pairing_failed_generate_a_new_qr");
                                                  return;
                                              }
                                              self.settings.server.text = server;
                                              self.settings.event.text = parsed[@"eventId"];
                                              self.settings.token.text = parsed[@"token"];
                                              self.settings.enabled.on = YES;
                                              [self dismissViewControllerAnimated:YES completion:nil];
                                              // User reviews the event and saves using the existing keychain
                                              // flow.
                                            });
                                          }] resume];
                                  }]];
        [self presentViewController:alert animated:YES completion:nil];
        break;
    }
}
@end
static void IPSShowScanner(UIViewController *presenter) {
    IPSScanner *scanner = IPSScanner.new;
    scanner.settings = (IPSSettingsController *)presenter;
    UINavigationController *nav = [[UINavigationController alloc] initWithRootViewController:scanner];
    nav.modalPresentationStyle = UIModalPresentationFormSheet;
    [presenter presentViewController:nav animated:YES completion:nil];
}
@interface IPSFileImport : NSObject <UIDocumentPickerDelegate>
@property(weak) UIViewController *presenter;
@end
static IPSFileImport *IPSImporter;
@implementation IPSFileImport
- (void)documentPicker:(UIDocumentPickerViewController *)controller
    didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls {
    NSURL *source = urls.firstObject;
    if (!source)
        return;
    BOOL scoped = [source startAccessingSecurityScopedResource];
    NSError *error = nil;
    NSDictionary *attrs = [NSFileManager.defaultManager attributesOfItemAtPath:source.path error:&error];
    if (!error && [attrs[NSFileSize] unsignedLongLongValue] > 100 * 1024 * 1024)
        error = [NSError
            errorWithDomain:@"IPS"
                       code:1
                   userInfo:@{
                       NSLocalizedDescriptionKey : IPSL(@"ui.choose_an_audio_file_smaller_than_100_mb")
                   }];
    AVAudioPlayer *probe = error ? nil : [[AVAudioPlayer alloc] initWithContentsOfURL:source error:&error];
    if (probe && [probe prepareToPlay]) {
        NSString *directory =
            [NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES)
                    .firstObject stringByAppendingPathComponent:@"IPS"];
        [NSFileManager.defaultManager createDirectoryAtPath:directory
                                withIntermediateDirectories:YES
                                                 attributes:nil
                                                      error:&error];
        NSString *temporary = [directory stringByAppendingPathComponent:@"emergency-import.audio"];
        NSString *target = [directory stringByAppendingPathComponent:@"emergency.audio"];
        [NSFileManager.defaultManager removeItemAtPath:temporary error:NULL];
        if (!error)
            [NSFileManager.defaultManager copyItemAtPath:source.path toPath:temporary error:&error];
        if (!error) {
            if ([NSFileManager.defaultManager fileExistsAtPath:target])
                [NSFileManager.defaultManager replaceItemAtURL:[NSURL fileURLWithPath:target]
                                                 withItemAtURL:[NSURL fileURLWithPath:temporary]
                                                backupItemName:nil
                                                       options:0
                                              resultingItemURL:NULL
                                                         error:&error];
            else
                [NSFileManager.defaultManager moveItemAtPath:temporary toPath:target error:&error];
        }
    } else if (!error)
        error = [NSError
            errorWithDomain:@"IPS"
                       code:2
                   userInfo:@{NSLocalizedDescriptionKey : IPSL(@"ui.this_audio_file_cannot_be_played")}];
    if (scoped)
        [source stopAccessingSecurityScopedResource];
    dispatch_after(
        dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.5 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
          UIAlertController *alert = [UIAlertController
              alertControllerWithTitle:error ? IPSL(@"ui.import_failed") : IPSL(@"ui.emergency_audio_saved")
                               message:
                                   error.localizedDescription
                                       ?: IPSL(@"ui.this_file_loops_if_youtube_is_also_unreachable_test_it")
                        preferredStyle:UIAlertControllerStyleAlert];
          [alert addAction:[UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]];
          [self.presenter presentViewController:alert animated:YES completion:nil];
        });
}
@end
static void IPSChooseEmergency(UIViewController *presenter) {
    IPSImporter = IPSFileImport.new;
    IPSImporter.presenter = presenter;
    UIDocumentPickerViewController *picker =
        [[UIDocumentPickerViewController alloc] initWithDocumentTypes:@[ @"public.audio" ]
                                                               inMode:UIDocumentPickerModeImport];
    picker.delegate = IPSImporter;
    picker.allowsMultipleSelection = NO;
    [presenter presentViewController:picker animated:YES completion:nil];
}
