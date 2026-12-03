// 9.43 exposes normalization through configuration rather than the old settings.
%hook YTHotConfigIosClientGlobalConfigImpl
- (BOOL)iosEnableAlbumLoudnessNormalization { return IPSEnabled() && [IPSD() boolForKey:@"IPS.normalization"] ? YES : %orig; }
%end
%hook YTColdConfigMusicClientConfigImpl
- (BOOL)iosEnableVolumeNormalizationSetting { return IPSEnabled() ? YES : %orig; }
%end
