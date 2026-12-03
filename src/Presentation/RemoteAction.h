static __weak UIButton *IPSRemoteAction;
static const void *IPSActionKey = &IPSActionKey;
static NSHashTable *IPSActionRows;
static const void *IPSRefreshKey = &IPSRefreshKey;
static const void *IPSPinnedKey = &IPSPinnedKey;
static void IPSMaintainRemoteSlot(UIView *host) {
    UIButton *button = objc_getAssociatedObject(host, IPSPinnedKey);
    if (!button || !IPSEnabled() || button.superview != host)
        return;
    if (!CGRectEqualToRect(button.frame, host.bounds))
        button.frame = host.bounds;
    [host bringSubviewToFront:button];
}
static void IPSLayoutRemoteAction(UIView *row);
static void IPSQueueActionRefresh(UIView *row) {
    if (objc_getAssociatedObject(row, IPSRefreshKey))
        return;
    objc_setAssociatedObject(row, IPSRefreshKey, @YES, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    __weak UIView *weakRow = row;
    dispatch_async(dispatch_get_main_queue(), ^{
      UIView *current = weakRow;
      if (!current)
          return;
      objc_setAssociatedObject(current, IPSRefreshKey, nil, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
      IPSLayoutRemoteAction(current);
    });
}
static void IPSUpdateRemoteAction(void) {
    BOOL connected =
        IPSEnabled() && IPSLastContact && -IPSLastContact.timeIntervalSinceNow < 12 && IPSFailures == 0;
    BOOL inactive = connected && IPSInactive;
    NSString *title = inactive    ? IPSL(@"ui.standby")
                      : connected ? IPSL(@"ui.connected_2")
                                  : IPSL(@"ui.disconnected");
    if (![[IPSRemoteAction titleForState:UIControlStateNormal] isEqual:title])
        [IPSRemoteAction setTitle:title forState:UIControlStateNormal];
    UIColor *color = inactive    ? UIColor.systemOrangeColor
                     : connected ? UIColor.systemGreenColor
                                 : UIColor.systemRedColor;
    [IPSRemoteAction setTitleColor:color forState:UIControlStateNormal];
    IPSRemoteAction.tintColor = color;
    IPSRemoteAction.accessibilityLabel = inactive    ? IPSL(@"ui.ips_standby_another_device_is_active")
                                         : connected ? IPSL(@"ui.ips_connected_open_connection_details")
                                                     : IPSL(@"ui.ips_disconnected_open_connection_details");
}
static void IPSLayoutRemoteAction(UIView *row) {
    static BOOL layingOut = NO;
    if (layingOut)
        return;
    layingOut = YES;
    @try {
        if (!IPSActionRows)
            IPSActionRows = [NSHashTable weakObjectsHashTable];
        [IPSActionRows addObject:row];
        UIButton *remote = objc_getAssociatedObject(row, IPSActionKey);
        if (!IPSEnabled()) {
            remote.hidden = YES;
            return;
        }
        NSMutableArray *targets = NSMutableArray.array;
        id download = IPSObject(row, @"downloadButton");
        if ([download isKindOfClass:UIView.class] && [download isDescendantOfView:row])
            [targets addObject:download];
        NSMutableArray *pending = [row.subviews mutableCopy];
        NSUInteger visited = 0;
        while (pending.count && visited++ < 700) {
            UIView *view = pending.lastObject;
            [pending removeLastObject];
            if (view == remote)
                continue;
            NSString *label = view.accessibilityLabel ?: @"";
            if ([view isKindOfClass:UIButton.class])
                label = [(UIButton *)view titleForState:UIControlStateNormal] ?: label;
            NSString *lower = label.lowercaseString;
            if (!lower.length && [view isKindOfClass:UILabel.class])
                lower = [(UILabel *)view text].lowercaseString ?: @"";
            BOOL match = IPSMatch(lower, @"^(delen|share|downloaden|download)(\\b|$)");
            if (match) {
                UIView *target = view;
                while (target.superview && target.superview != row &&
                       (target.bounds.size.height < 30 || target.bounds.size.width < 65))
                    target = target.superview;
                if (target.bounds.size.height <= 90 && target.bounds.size.width <= 350 &&
                    ![targets containsObject:target])
                    [targets addObject:target];
            } else
                [pending addObjectsFromArray:view.subviews];
        }
        UIView *anchor = nil;
        if ([download isKindOfClass:UIView.class] && [download isDescendantOfView:row])
            anchor = download;
        if (!anchor)
            for (UIView *target in targets) {
                NSString *label = (target.accessibilityLabel ?: @"").lowercaseString;
                if (IPSMatch(label, @"^(downloaden|download)(\\b|$)")) {
                    anchor = target;
                    break;
                }
            }
        if (!anchor && targets.count == 1)
            anchor = targets.firstObject;
        if (!anchor || anchor == row || [anchor isKindOfClass:UIScrollView.class] ||
            CGRectIsEmpty(anchor.bounds)) {
            remote.hidden = YES;
            return;
        }
        // Keep the native slot in the scroll content. Never union coordinates from
        // different parents or move a replacement across the scrolling viewport.
        if (!remote) {
            remote = [UIButton buttonWithType:UIButtonTypeSystem];
            [remote setImage:[UIImage systemImageNamed:@"appletvremote.gen1"] forState:UIControlStateNormal];
            remote.titleLabel.font = [UIFont systemFontOfSize:12 weight:UIFontWeightSemibold];
            remote.titleLabel.adjustsFontSizeToFitWidth = YES;
            remote.titleLabel.minimumScaleFactor = 0.5;
            remote.backgroundColor = [UIColor colorWithWhite:0.15 alpha:1];
            remote.layer.cornerRadius = 16;
            remote.clipsToBounds = YES;
            [remote addTarget:IPSMenu.class
                          action:@selector(show)
                forControlEvents:UIControlEventTouchUpInside];
            objc_setAssociatedObject(row, IPSActionKey, remote, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        }
        if (remote.superview != anchor)
            [anchor addSubview:remote];
        objc_setAssociatedObject(anchor, IPSPinnedKey, remote, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
        if (!CGRectEqualToRect(remote.frame, anchor.bounds))
            remote.frame = anchor.bounds;
        remote.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
        remote.hidden = NO;
        [anchor bringSubviewToFront:remote];
        IPSRemoteAction = remote;
        IPSUpdateRemoteAction();
    } @finally {
        layingOut = NO;
    }
}
static void IPSRefreshRemoteAction(void) {
    IPSUpdateRemoteAction();
    for (UIView *row in IPSActionRows.allObjects)
        if (row.window)
            IPSLayoutRemoteAction(row);
}
