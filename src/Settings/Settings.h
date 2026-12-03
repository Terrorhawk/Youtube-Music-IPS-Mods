static UIViewController *IPSPresenter(void) {
    for (UIWindow *window in UIApplication.sharedApplication.windows) {
        if (!window.isKeyWindow)
            continue;
        UIViewController *vc = window.rootViewController;
        while (vc.presentedViewController)
            vc = vc.presentedViewController;
        return vc;
    }
    return nil;
}
static void IPSShowScanner(UIViewController *presenter);
static void IPSChooseEmergency(UIViewController *presenter);
@interface IPSSettingsController : UITableViewController
@property UITextField *server, *event, *token, *deviceName;
@property UISwitch *enabled, *ads, *background, *sponsor, *normalization, *awake;
@property UISegmentedControl *minimumQuality;
@property UISwitch *fade, *queueCross;
@property UITextField *fadeInSeconds, *fadeOutSeconds, *crossSeconds;
- (void)transitionChanged:(UISwitch *)sender;
@end
@implementation IPSSettingsController
- (void)viewDidLoad {
    [super viewDidLoad];
    self.title = @"IPS Player";
    self.navigationItem.leftBarButtonItem =
        [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemCancel
                                                      target:self
                                                      action:@selector(cancel)];
    self.navigationItem.rightBarButtonItem =
        [[UIBarButtonItem alloc] initWithBarButtonSystemItem:UIBarButtonSystemItemSave
                                                      target:self
                                                      action:@selector(save)];
    self.server = [self field:IPSSetting(@"url") placeholder:@"https://your-server.example/event"];
    self.event = [self field:IPSSetting(@"event") placeholder:IPSL(@"ui.empty_default_event")];
    self.token = [self field:@""
                 placeholder:IPSToken().length ? IPSL(@"ui.saved_leave_empty_to_keep")
                                               : IPSL(@"ui.pairing_token_from_administration")];
    self.token.secureTextEntry = YES;
    self.deviceName =
        [self field:IPSSetting(@"deviceName").length ? IPSSetting(@"deviceName") : UIDevice.currentDevice.name
            placeholder:IPSL(@"ui.device_name")];
    self.enabled = UISwitch.new;
    self.enabled.on = IPSEnabled();
    NSDictionary *settings = [IPSD() dictionaryForKey:@"YTMUltimate"];
    self.ads = UISwitch.new;
    self.ads.on = [settings[@"noAds"] boolValue];
    self.sponsor = UISwitch.new;
    self.sponsor.on = [IPSD() boolForKey:@"IPS.sponsorBlock"];
    self.normalization = UISwitch.new;
    self.normalization.on = [IPSD() boolForKey:@"IPS.normalization"];
    self.minimumQuality = [[UISegmentedControl alloc]
        initWithItems:@[ @"Auto", IPSL(@"ui.low"), IPSL(@"ui.normal"), IPSL(@"ui.high") ]];
    self.minimumQuality.selectedSegmentIndex =
        MIN(3, MAX(0, [IPSD() integerForKey:@"IPS.minimumAudioQuality"] / 10));
    self.fadeInSeconds = [self field:[NSString stringWithFormat:@"%.1f", IPSFadeSeconds(@"IPS.fadeInSeconds")]
                         placeholder:IPSL(@"ui.0_to_8_seconds")];
    self.fadeOutSeconds =
        [self field:[NSString stringWithFormat:@"%.1f", IPSFadeSeconds(@"IPS.fadeOutSeconds")]
            placeholder:IPSL(@"ui.0_to_8_seconds")];
    self.crossSeconds = [self field:[NSString stringWithFormat:@"%.1f", IPSCrossSeconds()]
                        placeholder:IPSL(@"ui.1_to_8_seconds")];
    self.queueCross = UISwitch.new;
    self.queueCross.on = [IPSD() boolForKey:@"IPS.queueCrossfade"];
    self.fade = UISwitch.new;
    self.fade.on = [IPSD() boolForKey:@"IPS.fade"];
    self.awake = UISwitch.new;
    self.awake.on = [IPSD() boolForKey:@"IPS.keepAwake"];
    self.background = UISwitch.new;
    self.background.on = [settings[@"backgroundPlayback"] boolValue];
    if (self.queueCross.on)
        self.fade.on = NO;
    [self.queueCross addTarget:self
                        action:@selector(transitionChanged:)
              forControlEvents:UIControlEventValueChanged];
    [self.fade addTarget:self
                  action:@selector(transitionChanged:)
        forControlEvents:UIControlEventValueChanged];
    [self transitionChanged:nil];
}
- (UITextField *)field:(NSString *)value placeholder:(NSString *)placeholder {
    UITextField *field = UITextField.new;
    field.text = value;
    field.placeholder = placeholder;
    field.autocapitalizationType = UITextAutocapitalizationTypeNone;
    field.autocorrectionType = UITextAutocorrectionTypeNo;
    field.clearButtonMode = UITextFieldViewModeWhileEditing;
    return field;
}
- (NSInteger)numberOfSectionsInTableView:(UITableView *)tableView {
    return 3;
}
- (NSInteger)tableView:(UITableView *)tableView numberOfRowsInSection:(NSInteger)section {
    return section == 0 ? 5 : section == 1 ? 11 : 2;
}
- (NSString *)tableView:(UITableView *)tableView titleForHeaderInSection:(NSInteger)section {
    return section == 0   ? IPSL(@"ui.remote_connection")
           : section == 1 ? IPSL(@"ui.playback")
                          : IPSL(@"ui.pairing_and_emergency_audio");
}
- (NSString *)tableView:(UITableView *)tableView titleForFooterInSection:(NSInteger)section {
    if (section == 0)
        return [NSString
            stringWithFormat:IPSL(@"ui.nlast_server_contact_nfailed_contacts_lu_nlocal_fallback_nlive_show"),
                             IPSConnection,
                             IPSLastContact
                                 ? [NSDateFormatter localizedStringFromDate:IPSLastContact
                                                                  dateStyle:NSDateFormatterShortStyle
                                                                  timeStyle:NSDateFormatterMediumStyle]
                                 : IPSL(@"ui.none_yet"),
                             (unsigned long)IPSFailures,
                             IPSOfflineFallback ? IPSL(@"ui.active") : IPSL(@"ui.inactive"),
                             IPSConfig
                                 ? ([IPSConfig[@"online"] boolValue] ? IPSL(@"ui.off") : IPSL(@"ui.active"))
                                 : IPSL(@"ui.unknown")];
    if (section == 1)
        return [NSString
            stringWithFormat:IPSL(@"ui.choose_crossfade_or_fade_in_out_n_nplayback_status"), IPSCrossInfo];
    if (section == 2)
        return [NSString
            stringWithFormat:IPSL(@"ui.qr_pairing_or_local_emergency_audio_n_nyt_music_ips"),
                             [NSBundle.mainBundle objectForInfoDictionaryKey:@"IPSBuildVersion"]
                                 ?: IPSL(@"ui.unknown"),
                             [NSBundle.mainBundle objectForInfoDictionaryKey:@"CFBundleShortVersionString"]
                                 ?: IPSL(@"ui.unknown")];
    return nil;
}
- (UITableViewCell *)tableView:(UITableView *)tableView cellForRowAtIndexPath:(NSIndexPath *)path {
    UITableViewCell *cell = [[UITableViewCell alloc] initWithStyle:UITableViewCellStyleDefault
                                                   reuseIdentifier:nil];
    if (path.section == 0 && path.row < 4) {
        UITextField *field = path.row == 0   ? self.server
                             : path.row == 1 ? self.event
                             : path.row == 2 ? self.token
                                             : self.deviceName;
        [cell.contentView addSubview:field];
        field.translatesAutoresizingMaskIntoConstraints = NO;
        [NSLayoutConstraint activateConstraints:@[
            [field.leadingAnchor constraintEqualToAnchor:cell.contentView.leadingAnchor constant:16],
            [field.trailingAnchor constraintEqualToAnchor:cell.contentView.trailingAnchor constant:-16],
            [field.topAnchor constraintEqualToAnchor:cell.contentView.topAnchor constant:8],
            [field.bottomAnchor constraintEqualToAnchor:cell.contentView.bottomAnchor constant:-8]
        ]];
    } else if (path.section == 1 && path.row >= 6) {
        if (path.row == 6) {
            cell.textLabel.text = IPSL(@"ui.crossfade");
            cell.accessoryView = self.queueCross;
        } else if (path.row == 8) {
            cell.textLabel.text = IPSL(@"ui.fade_in_fade_out");
            cell.accessoryView = self.fade;
        } else {
            UITextField *field = path.row == 7   ? self.crossSeconds
                                 : path.row == 9 ? self.fadeInSeconds
                                                 : self.fadeOutSeconds;
            cell.textLabel.text = path.row == 7   ? IPSL(@"ui.crossfade_seconds_1_8")
                                  : path.row == 9 ? IPSL(@"ui.fade_in_seconds_0_8")
                                                  : IPSL(@"ui.fade_out_seconds_0_8");
            cell.accessoryView = field;
            field.frame = CGRectMake(0, 0, 85, 38);
        }
    } else if (path.section == 1 && path.row == 5) {
        cell.textLabel.text = IPSL(@"ui.minimum_audio_quality");
        cell.accessoryView = self.minimumQuality;
    } else if (path.section == 2) {
        cell.textLabel.text =
            path.row == 0 ? IPSL(@"ui.scan_pairing_qr") : IPSL(@"ui.choose_local_emergency_audio");
        cell.accessoryType = UITableViewCellAccessoryDisclosureIndicator;
    } else {
        cell.textLabel.text = path.section == 0 ? IPSL(@"ui.ips_mode_enabled") : @[
            IPSL(@"ui.ad_filter"), IPSL(@"ui.background_audio"), IPSL(@"ui.sponsorblock_optional"),
            IPSL(@"ui.loudness_normalization"), IPSL(@"ui.keep_screen_awake")
        ][path.row];
        cell.accessoryView =
            path.section == 0
                ? self.enabled
                : @[ self.ads, self.background, self.sponsor, self.normalization, self.awake ][path.row];
    }
    return cell;
}
- (void)tableView:(UITableView *)tableView didSelectRowAtIndexPath:(NSIndexPath *)path {
    [tableView deselectRowAtIndexPath:path animated:YES];
    if (path.section != 2)
        return;
    if (path.row == 0)
        IPSShowScanner(self);
    else
        IPSChooseEmergency(self);
}
- (void)cancel {
    [self dismissViewControllerAnimated:YES completion:nil];
}
- (void)save {
    NSString *url =
        [self.server.text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    NSURL *parsed = [NSURL URLWithString:url];
    NSString *event =
        [self.event.text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
    NSString *newToken = self.token.text ?: @"";
    NSString *error = nil;
    if (self.queueCross.on && self.fade.on)
        error = IPSL(@"ui.choose_crossfade_or_fade_in_out");
    NSArray *fields = @[ self.fadeInSeconds, self.fadeOutSeconds, self.crossSeconds ];
    NSMutableArray *seconds = NSMutableArray.array;
    for (NSUInteger i = 0; i < fields.count; i++) {
        NSString *value = [((UITextField *)fields[i]).text stringByReplacingOccurrencesOfString:@","
                                                                                     withString:@"."];
        NSScanner *scanner = [NSScanner scannerWithString:value ?: @""];
        double number;
        if (![scanner scanDouble:&number] || !scanner.isAtEnd || !isfinite(number) ||
            number < (i == 2 ? 1 : 0) || number > 8) {
            error = IPSL(@"ui.fade_in_out_0_to_8_sec_crossfade_1_to");
            break;
        }
        [seconds addObject:@(number)];
    }
    if (!error) {
        for (NSUInteger i = 0; i < 3; i++)
            [IPSD() setObject:seconds[i]
                       forKey:@[ @"IPS.fadeInSeconds", @"IPS.fadeOutSeconds", @"IPS.crossfadeSeconds" ][i]];
    }
    if (self.enabled.on && (![parsed.scheme isEqual:@"https"] || !parsed.host.length || parsed.user ||
                            parsed.password || parsed.query || parsed.fragment))
        error = IPSL(@"ui.use_an_https_server_url_without_credentials_query_or_fragment");
    if (event.length && !IPSMatch(event, @"^[A-Za-z0-9_-]{1,64}$"))
        error = IPSL(@"ui.event_id_up_to_64_letters_digits_hyphens_or_underscores");
    if (newToken.length && (newToken.length < 24 || newToken.length > 256))
        error = IPSL(@"ui.the_pairing_token_must_contain_24_to_256_characters");
    BOOL changed = ![url isEqual:IPSSetting(@"url")] || ![event isEqual:IPSSetting(@"event")];
    if (self.enabled.on && !newToken.length && (changed || IPSToken().length < 24))
        error = IPSL(@"ui.enter_the_pairing_token_for_this_server_and_event");
    if (newToken.length && !error && !IPSStoreToken(newToken))
        error = IPSL(@"ui.the_pairing_token_could_not_be_saved");
    if (!error)
        [IPSD() setBool:self.queueCross.on forKey:@"IPS.queueCrossfade"];
    if (error) {
        UIAlertController *alert = [UIAlertController alertControllerWithTitle:IPSL(@"ui.check_settings")
                                                                       message:error
                                                                preferredStyle:UIAlertControllerStyleAlert];
        [alert addAction:[UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:nil]];
        [self presentViewController:alert animated:YES completion:nil];
        return;
    }
    [IPSD() setObject:[self.deviceName.text
                          stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet]
                          ?: @""
               forKey:@"IPS.deviceName"];
    [IPSD() setObject:url forKey:@"IPS.url"];
    [IPSD() setObject:event forKey:@"IPS.event"];
    [IPSD() setBool:self.enabled.on forKey:@"IPS.enabled"];
    if (!self.enabled.on)
        IPSLeaveRemote();
    IPSFadeCancel();
    [IPSD() setBool:self.fade.on forKey:@"IPS.fade"];
    [IPSD() setInteger:self.minimumQuality.selectedSegmentIndex * 10 forKey:@"IPS.minimumAudioQuality"];
    [IPSD() setBool:self.sponsor.on forKey:@"IPS.sponsorBlock"];
    [IPSD() setBool:self.normalization.on forKey:@"IPS.normalization"];
    [IPSD() setBool:self.awake.on forKey:@"IPS.keepAwake"];
    NSMutableDictionary *options =
        [[IPSD() dictionaryForKey:@"YTMUltimate"] mutableCopy] ?: NSMutableDictionary.dictionary;
    options[@"YTMUltimateIsEnabled"] = @YES;
    options[@"noAds"] = @(self.ads.on);
    options[@"backgroundPlayback"] = @(self.background.on);
    options[@"disableAutoRadio"] = @YES;
    [IPSD() setObject:options forKey:@"YTMUltimate"];
    if (changed) {
        IPSConfig = nil;
        IPSAllowFallback = NO;
        IPSOfflineFallback = NO;
        IPSFailures = 0;
        IPSLastContact = nil;
        IPSDesiredID = nil;
        IPSEndedEvent = nil;
        IPSEndedID = nil;
        [IPSD() removeObjectForKey:@"IPS.desiredVideoId"];
    }
    [IPSD() synchronize];
    IPSGeneration++;
    IPSBusy = NO;
    IPSResetUserTransport(changed || !self.enabled.on);
    if (changed)
        IPSResetControlOrder();
    IPSClockOffset = 0;
    UIApplication.sharedApplication.idleTimerDisabled = self.enabled.on && self.awake.on;
    IPSNextPoll = 0;
    [IPSEmergency stop];
    IPSRefreshRemoteAction();
    [self dismissViewControllerAnimated:YES
                             completion:^{
                               IPSTick();
                             }];
}
- (void)transitionChanged:(UISwitch *)sender {
    if (sender == self.queueCross && self.queueCross.on)
        [self.fade setOn:NO animated:YES];
    if (sender == self.fade && self.fade.on)
        [self.queueCross setOn:NO animated:YES];
    self.queueCross.enabled = !self.fade.on;
    self.fade.enabled = !self.queueCross.on;
    self.crossSeconds.enabled = self.queueCross.on;
    self.fadeInSeconds.enabled = self.fade.on;
    self.fadeOutSeconds.enabled = self.fade.on;
}

@end

@interface IPSMenu : NSObject
+ (void)show;
+ (void)gesture:(UILongPressGestureRecognizer *)gesture;
@end
@implementation IPSMenu
+ (void)show {
    UIViewController *presenter = IPSPresenter();
    if (!presenter || [presenter isKindOfClass:IPSSettingsController.class] ||
        [presenter isKindOfClass:UIAlertController.class])
        return;
    UINavigationController *nav = [[UINavigationController alloc]
        initWithRootViewController:[[IPSSettingsController alloc]
                                       initWithStyle:UITableViewStyleInsetGrouped]];
    nav.modalPresentationStyle = UIModalPresentationFormSheet;
    [presenter presentViewController:nav animated:YES completion:nil];
}
+ (void)gesture:(UILongPressGestureRecognizer *)gesture {
    if (gesture.state == UIGestureRecognizerStateBegan)
        [self show];
}
@end

// The sole foreground observer calls this after its finite background task ends.
static void IPSConfigureForegroundUI(void) {
    UIApplication.sharedApplication.idleTimerDisabled = IPSEnabled() && [IPSD() boolForKey:@"IPS.keepAwake"];
    for (UIWindow *window in UIApplication.sharedApplication.windows)
        if (window.isKeyWindow) {
            BOOL installed = NO;
            for (UIGestureRecognizer *g in window.gestureRecognizers)
                if (g.name && [g.name isEqual:@"IPS.settings"])
                    installed = YES;
            if (!installed) {
                UILongPressGestureRecognizer *gesture = [[UILongPressGestureRecognizer
                    alloc] initWithTarget:IPSMenu.class action:@selector(gesture:)];
                gesture.name = @"IPS.settings";
                gesture.numberOfTouchesRequired = 3;
                gesture.minimumPressDuration = 1;
                gesture.cancelsTouchesInView = NO;
                [window addGestureRecognizer:gesture];
            }
        }
}
