// Native hooks present only in YouTube Music 8.21.3.
%hook YTMNowPlayingView
- (void)setSecondaryActionBarWithElementRenderer:(id)renderer parentResponder:(id)responder context:(id)context { %orig; IPSQueueActionRefresh((UIView *)self); }
%end

%hook YTMSettingsImpl
- (BOOL)isAlbumVolumeNormalizationEnabled { return IPSEnabled() && [IPSD() boolForKey:@"IPS.normalization"] ? YES : %orig; }
%end

%hook YTIPlayerResponse
- (BOOL)ytm_isAudioOnlyPlayable { return IPSEnabled() ? YES : %orig; }
%end

%hook YTUserDefaults
- (BOOL)enableAlbumVolumeNormalization { return IPSEnabled() && [IPSD() boolForKey:@"IPS.normalization"] ? YES : %orig; }
%end

%hook YTMAppResponderImpl
- (void)presentInterstitialGridPromoForEvent:(id)event { if (!IPSEnabled()) %orig; }
%end

%hook YTMAppResponderImpl
- (void)presentFullscreenPromoForEvent:(id)event { if (!IPSEnabled()) %orig; }
%end

%hook YTPlayerViewController
- (id)initWithServiceRegistryScope:(id)scope parentResponder:(id)parent overlayFactory:(id)overlay playbackCoordinator:(id)coordinator shouldDisableInternalPlayabilityResolution:(BOOL)a shouldDisableSpeedyGNotifications:(BOOL)b shouldDelayAdsPlaybackCoordinatorCreation:(BOOL)c shouldDisablePromoNotifications:(BOOL)d shouldEnableMediaDrivenPrefetch:(BOOL)e {
    id result=%orig;IPSCaptureFactory8(scope,parent,overlay,coordinator);return result;
}
%end

%hook YTPlayerViewController
- (id)initWithServiceRegistryScope:(id)scope parentResponder:(id)parent overlayFactory:(id)overlay playbackCoordinator:(id)coordinator shouldDisableInternalPlayabilityResolution:(BOOL)a shouldDisableSpeedyGNotifications:(BOOL)b shouldDelayAdsPlaybackCoordinatorCreation:(BOOL)c shouldDisablePromoNotifications:(BOOL)d {
    id result=%orig;IPSCaptureFactory8(scope,parent,overlay,coordinator);return result;
}
%end

%hook YTPlayerViewController
- (id)initWithServiceRegistryScope:(id)scope parentResponder:(id)parent overlayFactory:(id)overlay playbackCoordinator:(id)coordinator {
    id result=%orig;IPSCaptureFactory8(scope,parent,overlay,coordinator);return result;
}
%end
