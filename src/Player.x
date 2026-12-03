// IPS player adapter. Private app selectors require physical validation on 8.21.3.
#import <UIKit/UIKit.h>
#import <Security/Security.h>
#import <objc/message.h>
#import <math.h>
#import <string.h>
#import <AVFoundation/AVFoundation.h>
#import <MediaPlayer/MediaPlayer.h>
#include "Localization.h"


#include "Core/State.h"
#include "Core/NativeRuntime.h"
#include "Network/Credentials.h"
#include "Network/HTTP.h"
#include "Playback/Commands.h"
#include "Playback/Fade.h"
#include "Playback/PlayerFactory.h"
#include "Playback/Crossfade.h"
#include "Presentation/NativeSurface.h"
#include "Network/RemoteSession.h"
#include "Playback/SponsorBlock.h"
#include "Playback/Fallback.h"
#include "Network/Sync.h"
#include "Playback/Monitor.h"
#include "Presentation/State.h"
#include "Presentation/Metadata.h"
#include "Presentation/LocalPlayerBar.h"
#include "Presentation/Artwork.h"
#include "Presentation/NowPlaying.h"
#include "Core/Lifecycle.h"
#include "Settings/Settings.h"

@interface YTMAccountButton : UIButton
- (id)initWithTitle:(id)title identifier:(id)identifier icon:(id)icon actionBlock:(void(^)(BOOL))block;
@end
%hook YTMAvatarAccountView
- (void)setAccountMenuUpperButtons:(id)upper lowerButtons:(id)lower {
    id button=[[%c(YTMAccountButton) alloc] initWithTitle:@"IPS Player" identifier:@"ips-player" icon:[UIImage systemImageNamed:@"antenna.radiowaves.left.and.right"] actionBlock:^(BOOL finished){ [IPSMenu show]; }];
    NSMutableArray *buttons=[NSMutableArray arrayWithArray:lower ?: @[]];
    if (button) [buttons addObject:button];
    %orig(upper,buttons);
}
%end
%hook YTPlayerViewController
- (void)viewDidAppear:(BOOL)animated { %orig; if(IPSHoldActive() && self!=IPSPlayer){if(!(IPSCrossRunning() && self==IPSOutgoing && [IPSObject(self,@"currentVideoID") isEqual:IPSQueueOutgoing])){BOOL auxiliary=IPSAuxiliaryEvent;IPSAuxiliaryEvent=YES;IPSInvoke(self,@"pause");IPSAuxiliaryEvent=auxiliary;}return;} IPSPlayer=self; }
- (void)playbackController:(id)controller didActivateVideo:(id)video withPlaybackData:(id)data {
    if (IPSConstructingPlayer || (self==IPSIncomingPlayer && self!=IPSPlayer)) { if(IPSShouldMute(self)){float zero=0;IPSVolume(self,&zero,YES);} IPSAuxiliaryEvent=YES; %orig; IPSAuxiliaryEvent=NO; if(IPSShouldMute(self)){float zero=0;IPSVolume(self,&zero,YES);} return; } %orig; if(IPSHoldActive() && self!=IPSPlayer){if(!(IPSCrossRunning() && self==IPSOutgoing && [IPSObject(self,@"currentVideoID") isEqual:IPSQueueOutgoing])){BOOL auxiliary=IPSAuxiliaryEvent;IPSAuxiliaryEvent=YES;IPSInvoke(self,@"pause");IPSAuxiliaryEvent=auxiliary;}return;} IPSPlayer=self; IPSKnownPlaying=NO;
    IPSProgressAt=NSDate.date.timeIntervalSince1970; IPSProgressVideo=IPSVideo(); IPSLastPosition=0;
    if(!IPSCrossRunning() && [IPSVideo() isEqual:IPSDesiredID] && IPSPendingLoadCommand.length){IPSActiveLoadCommand=IPSPendingLoadCommand;IPSPendingLoadCommand=nil;}
    IPSFetchSegments(); IPSFadeActivated();
    NSString *actual=IPSVideo();
    if (IPSEnabled() && IPSDesiredID.length && actual.length && ![actual isEqual:IPSDesiredID]) IPSInvoke(self,@"pause");
}
- (void)playbackControllerDidFinishPlayback:(id)controller {
    if (self==IPSIncomingPlayer && self!=IPSPlayer) { %orig; return; }
    if (IPSDualHandleEnd(self)) { %orig; return; }
    NSString *finished=IPSVideo();
    %orig;
    if (IPSEnabled() && IPSDesiredID.length && [finished isEqual:IPSDesiredID]) {
        IPSEndedID=finished; IPSEndedEvent=NSUUID.UUID.UUIDString; IPSPlaying=NO; IPSKnownPlaying=YES;
        IPSInvoke(self,@"pause"); IPSNextPoll=0; IPSTick();
    }
}
%end
%hook YTMNowPlayingViewController
- (void)setPlaying:(BOOL)playing { if(IPSConstructingPlayer || IPSAuxiliaryEvent){return;} BOOL changed=!IPSKnownPlaying || IPSPlaying!=playing; %orig; IPSNowPlaying=self; IPSPlaying=playing; IPSKnownPlaying=YES; if (changed) IPSNextPoll=0; }
%end

%ctor {
    dispatch_async(dispatch_get_main_queue(),^{
        // Retired preferences have no UI or runtime implementation in V0.6.
        [IPSD() removeObjectForKey:@"IPS.nativeCrossfadeTest"];
        [IPSD() removeObjectForKey:@"IPS.showStatusOverlay"];
        if([IPSD() boolForKey:@"IPS.queueCrossfade"])[IPSD() setBool:NO forKey:@"IPS.fade"];
        if (!IPSSetting(@"playerId").length) [IPSD() setObject:NSUUID.UUID.UUIDString forKey:@"IPS.playerId"];
        IPSDesiredID=IPSSetting(@"desiredVideoId");
        if (![IPSD() objectForKey:@"IPS.keepAwake"]) [IPSD() setBool:YES forKey:@"IPS.keepAwake"];
        NSMutableDictionary *options=[[IPSD() dictionaryForKey:@"YTMUltimate"] mutableCopy] ?: NSMutableDictionary.dictionary;
        for (NSString *key in @[@"YTMUltimateIsEnabled",@"noAds",@"backgroundPlayback",@"disableAutoRadio"]) if (!options[key]) options[key]=@YES;
        [IPSD() setObject:options forKey:@"YTMUltimate"];
        NSURLSessionConfiguration *config=NSURLSessionConfiguration.ephemeralSessionConfiguration;
        config.HTTPShouldSetCookies=NO; config.HTTPCookieStorage=nil; config.URLCache=nil;
        IPSSession=[NSURLSession sessionWithConfiguration:config delegate:IPSNetworkDelegate.new delegateQueue:nil];
        IPSConfig=[IPSD() dictionaryForKey:IPSConfigKey()];
        IPSAllowFallback=[IPSConfig[@"allowFallback"] boolValue];
        IPSFallbackIndex=[IPSConfig[@"nextIndex"] unsignedIntegerValue];
        IPSProgressAt=NSDate.date.timeIntervalSince1970;
        IPSStartPresentation();
    });
}

#include "Settings/Pairing.h"
#include "Presentation/RemoteAction.h"
// Focused hooks based on YTMusicUltimate e5530b1 and verified 8.21.3 method metadata.
// GPL-3.0 provenance: ../../vendor/YTMusicUltimate/LICENSE and docs/DEPENDENCIES.md.
%hook UIView
- (void)didAddSubview:(UIView *)view { %orig; IPSMaintainRemoteSlot(self); }
%end
%hook YTMVideoOverlayView
- (void)layoutSubviews { %orig; IPSLayoutRemoteAction((UIView *)self); }
%end
%hook YTMActionRowView
- (void)layoutSubviews { %orig; IPSLayoutRemoteAction((UIView *)self); }
- (void)setButtonRenderers:(id)renderers { %orig; IPSQueueActionRefresh((UIView *)self); }
%end
%hook YTMNowPlayingView
- (void)layoutSubviews { %orig; IPSLayoutRemoteAction((UIView *)self); }
- (void)setActionBarWithElementRenderer:(id)renderer parentResponder:(id)responder context:(id)context { %orig; IPSQueueActionRefresh((UIView *)self); }

- (void)setActionBarWithButtonRenderers:(id)renderers delegate:(id)delegate { %orig; IPSQueueActionRefresh((UIView *)self); }
%end
%hook YTMSettingsImpl
- (BOOL)initialFormatAudioOnly { return IPSEnabled() ? YES : %orig; }

- (id)initialFormatAudioQualityConfig {
    id original=%orig;
    if (!IPSEnabled()) return original;
    // Original 8.21.3 initializer uses int qualities 10/20/30; 30 is the high tier.
    // Keep minimum zero: a missing high stream must not make a track unplayable.
    Class cls=NSClassFromString(@"MLAudioQualityConfig");
    SEL sel=NSSelectorFromString(@"initWithMinWiFiQuality:maxWiFiQuality:minCellularQuality:maxCellularQuality:");
    id allocated=[cls alloc]; NSMethodSignature *sig=[allocated methodSignatureForSelector:sel];
    if (!sig || sig.numberOfArguments!=6 || sig.methodReturnType[0]!='@') return original;
    for (NSUInteger i=2;i<6;i++) if (strcmp([sig getArgumentTypeAtIndex:i],@encode(int))) return original;
    int minimum=(int)[IPSD() integerForKey:@"IPS.minimumAudioQuality"];
    if (minimum!=10 && minimum!=20 && minimum!=30) minimum=0;
    id result=((id(*)(id,SEL,int,int,int,int))objc_msgSend)(allocated,sel,minimum,30,minimum,30);
    return result ?: original;
}
%end
%hook YTMQueueConfigImpl
- (BOOL)noVideoModeEnabledForMusic { return IPSEnabled() ? YES : %orig; }
- (BOOL)noVideoModeEnabledForPodcasts { return IPSEnabled() ? YES : %orig; }
%end
%hook YTMAudioVideoModeControllerInternalImpl
- (BOOL)isAudioOnlyBlocked { return IPSEnabled() ? NO : %orig; }
%end
%hook YTIPlayerResponse

- (BOOL)isAudioOnlyAvailabilityBlocked { return IPSEnabled() ? NO : %orig; }
- (id)ytm_audioOnlyUpsell { return IPSEnabled() ? nil : %orig; }
%end

%hook YTYouThereControllerImpl
- (BOOL)shouldShowYouTherePrompt { return IPSEnabled() ? NO : %orig; }
- (void)showYouTherePrompt { if (!IPSEnabled()) %orig; }
%end
%hook YTColdConfig
- (BOOL)enableYouthereCommandsOnIos { return IPSEnabled() ? NO : %orig; }
- (BOOL)iosEnableNewPromoForcingSettingsPage { return IPSEnabled() ? NO : %orig; }
%end
%hook YTMUpsellDialogController
- (void)showUpsellDialogWithUpsell:(id)upsell upsellParentResponder:(id)responder { if (!IPSEnabled()) %orig; }
- (void)showUpsellDialogWithUpsellResponderEvent:(id)event { if (!IPSEnabled()) %orig; }
- (void)showUpsellDialogWithUpsell:(id)upsell videoID:(id)video toastType:(long long)type upsellParentResponder:(id)responder shouldDismissOnBackgroundTap:(BOOL)dismiss { if (!IPSEnabled()) %orig; }
%end
%hook YTMIntegrationsSettingsViewController
- (void)showUpsellingDialog { if (!IPSEnabled()) %orig; }
- (void)showPromotionScreen { if (!IPSEnabled()) %orig; }
%end
%hook YTMAppResponderImpl


- (void)presentInterstitialPromoForEvent:(id)event { if (!IPSEnabled()) %orig; }
%end
%hook YTPromosheetController
- (void)presentPromosheetWithEvent:(id)event { if (!IPSEnabled()) %orig; }
%end
static BOOL IPSAccountToast(id message) {
    // Only a recognizable account confirmation during an IPS track load.
    // Never hide sign-in failures, alerts or general playback errors.
    if (!IPSEnabled() || !IPSLastRemoteLoad || NSDate.date.timeIntervalSince1970-IPSLastRemoteLoad>10) return NO;
    NSString *text=[message isKindOfClass:NSString.class] ? message : [message isKindOfClass:NSAttributedString.class] ? [message string] : nil;
    if (!text) return NO;
    return IPSMatch(text,@"(?i)^(?:je bent (?:nu )?ingelogd als|ingelogd als|signed in as|you(?:â€™|')?re signed in as)\\s+.+");
}
%hook YTMToastController
- (void)showMessage:(id)message { if (!IPSAccountToast(message)) %orig; }
- (void)showMessage:(id)message infoType:(long long)type { if (!IPSAccountToast(message)) %orig; }
- (void)showMessage:(id)message infoType:(long long)type duration:(double)duration { if (!IPSAccountToast(message)) %orig; }
- (void)showMessage:(id)message action:(id)action infoType:(long long)type duration:(double)duration { if (!IPSAccountToast(message)) %orig; }
- (void)showMessage:(id)message HUDMessageAction:(id)action infoType:(long long)type duration:(double)duration { if (!IPSAccountToast(message)) %orig; }
%end

%hook YTPlayerViewController



- (void)loadWithPlayerPlayback:(id)playback { IPSCapturePlayback(self,playback);%orig; }
%end

%hook YTPlayerViewController
- (id)initWithServiceRegistryScope:(id)scope playerViewControllerTraits:(id)traits parentResponder:(id)parent overlayFactory:(id)overlay playbackCoordinator:(id)coordinator {
    id result=%orig;IPSCaptureFactory9(scope,traits,parent,overlay,coordinator);return result;
}
- (id)initWithServiceRegistryScope:(id)scope playerViewControllerTraits:(id)traits parentResponder:(id)parent overlayFactory:(id)overlay playbackCoordinator:(id)coordinator recompositeProvider:(id)recomposite shouldDisableInternalPlayabilityResolution:(BOOL)a shouldDelayAdsPlaybackCoordinatorCreation:(BOOL)b shouldDisablePromoNotifications:(BOOL)c shouldEnableMediaDrivenPrefetch:(BOOL)d {
    id result=%orig;IPSCaptureFactory9(scope,traits,parent,overlay,coordinator);return result;
}
- (id)initWithServiceRegistryScope:(id)scope playerViewControllerTraits:(id)traits parentResponder:(id)parent overlayFactory:(id)overlay playbackCoordinator:(id)coordinator recompositeProvider:(id)recomposite playabilityResolutionUIController:(id)resolution shouldDelayAdsPlaybackCoordinatorCreation:(BOOL)b shouldDisablePromoNotifications:(BOOL)c shouldEnableMediaDrivenPrefetch:(BOOL)d {
    id result=%orig;IPSCaptureFactory9(scope,traits,parent,overlay,coordinator);return result;
}
%end

%hook YTPlayerViewController
- (void)setVolume:(float)volume { %orig(IPSShouldMute(self) ? 0 : volume); }
- (float)volume { return IPSShouldMute(self) ? 0 : %orig; }
- (void)play { if(IPSLocalPlaybackPaused())return; if(IPSHoldActive() && self!=IPSPlayer && self!=IPSIncomingPlayer)return; if (IPSShouldMute(self)) {float zero=0;IPSVolume(self,&zero,YES);} %orig; }
- (void)playbackController:(id)controller didLoadContentPlaybackData:(id)data {
    if (IPSShouldMute(self)) {float zero=0;IPSVolume(self,&zero,YES);} %orig;
    if (IPSShouldMute(self)) {float zero=0;IPSVolume(self,&zero,YES);}
}
%end


// A temporary outgoing player must not erase the main player's system metadata.
%hook MPNowPlayingInfoCenter
- (void)setNowPlayingInfo:(NSDictionary *)info {
    if(IPSPublishingSystemInfo){%orig;return;}
    if(IPSHoldActive() && !IPSInactive)return;
    if(IPSConstructingPlayer || IPSAuxiliaryEvent || (IPSEnabled() && IPSCrossRunning() && !info.count))return;
    %orig;
}
%end

// The app also has an end path that internally transitions before DidFinish.
%hook YTPlayerViewController
- (void)playbackController:(id)controller didFinishPlaybackAndWillInternallyTransitionToNextPlayback:(BOOL)next {
    BOOL outgoing=IPSCrossRunning() && self==IPSOutgoing;
    if(outgoing)IPSOutgoingEnded=YES;
    else if(IPSEnabled() && self==IPSPlayer && [IPSVideo() isEqual:IPSDesiredID])IPSMarkEnded(IPSVideo());
    %orig;
    if(!outgoing)IPSNextPoll=0;
}
%end

%hook YTMWatchViewController
- (void)setPlayerViewController:(id)player { if(IPSHoldActive() && self==IPSWatchHost && !IPSBindingSurface && player!=IPSPlayer)return; %orig; IPSRememberWatch(self,player); }
- (id)detachPlayerViewController { if(IPSHoldActive() && self==IPSWatchHost && !IPSBindingSurface && IPSObject(self,@"playerViewController")==IPSPlayer)return IPSPlayer;return %orig; }
- (BOOL)isMatchingVideoOnPlayerAndWatchNext { if(IPSHoldActive() && self==IPSWatchHost)return YES;return %orig; }
- (void)setVideoTitle:(id)title videoArtist:(id)artist {
    if(IPSHoldActive() && self==IPSWatchHost){
        @try{
            NSDictionary *track=IPSTrackPresentation();id nativeTitle=IPSNativeTitleText(track[@"title"]),nativeArtist=IPSNativeFormattedText(track[@"artist"]);
            if(nativeTitle && nativeArtist)%orig(nativeTitle,nativeArtist);
            else IPSCrossInfo=IPSL(@"ui.native_title_unavailable_ips_metadata_remains_active");
        }@catch(NSException *error){IPSCrossInfo=[IPSL(@"ui.title_update_skipped") stringByAppendingString:error.reason ?: IPSL(@"ui.unknown")];}
        return;
    }%orig;
}
- (void)updateForPlayerState:(NSInteger)state { %orig(self==IPSWatchHost?IPSPresentedPlayerState(state):state); }
- (void)updateWatchViewForPlayerState:(NSInteger)state { %orig(self==IPSWatchHost?IPSPresentedPlayerState(state):state); }
- (void)updateNowPlayingViewControllerForPlayerState:(NSInteger)state { %orig(self==IPSWatchHost?IPSPresentedPlayerState(state):state); }
- (void)updateMiniPlayerViewControllerForPlayerState:(NSInteger)state { %orig(self==IPSWatchHost?IPSPresentedPlayerState(state):state); }
%end
%hook YTLocalPlaybackCoordinator
- (BOOL)isAnyControllerActivelyPlaying {
    BOOL original=%orig;if(original)return YES;
    static BOOL checking=NO;
    if(checking || !IPSHoldActive() || IPSInactive || self!=IPSPlayerFactoryArguments.lastObject || self==IPSOwnedCoordinator || self==IPSQueueCoordinator)return NO;
    BOOL playing=NO;checking=YES;
    @try{IPSActualPlaying(&playing);}@finally{checking=NO;}
    return playing;
}
%end
%hook YTMAppDelegate
- (BOOL)shouldAudioSessionActivateInBackground { if(IPSHoldActive() && [[[IPSD() dictionaryForKey:@"YTMUltimate"] objectForKey:@"backgroundPlayback"] boolValue])return YES;return %orig; }
%end
%hook YTMPlayerCarouselCell
- (void)updateThumbnail { if(IPSUpdateArtwork(self))return;objc_setAssociatedObject(self,&IPSArtworkVideoKey,nil,OBJC_ASSOCIATION_COPY_NONATOMIC);%orig;IPSUpdateArtwork(self); }
- (void)prepareForReuse { objc_setAssociatedObject(self,&IPSArtworkVideoKey,nil,OBJC_ASSOCIATION_COPY_NONATOMIC);%orig; }
%end
%hook YTMNowPlayingViewController
- (void)didTapPlayButton { if(IPSEnabled() && IPSPlayer){IPSRequestToggle();return;} %orig; }
- (void)didTapNextButton { if(IPSEnabled() && IPSPlayer){IPSRequestTransport(@"next");return;} %orig; }
- (void)didTapPrevButton { if(IPSEnabled() && IPSPlayer)return;%orig; }
%end
%hook YTMRemoteCommandHandler
- (NSInteger)handlePlayCommand:(id)event { if(IPSEnabled() && IPSPlayer){IPSRequestTransport(@"resume");return 0;} return %orig; }
- (NSInteger)handlePauseCommand:(id)event { if(IPSEnabled() && IPSPlayer){IPSRequestTransport(@"pause");return 0;} return %orig; }
- (NSInteger)handleTogglePlayPauseCommand:(id)event { if(IPSEnabled() && IPSPlayer){IPSRequestToggle();return 0;} return %orig; }
- (void)handleRemoteControlEvent:(NSInteger)event {
    if(IPSEnabled() && IPSPlayer){
        if(event==UIEventSubtypeRemoteControlPlay)IPSRequestTransport(@"resume");
        else if(event==UIEventSubtypeRemoteControlPause || event==UIEventSubtypeRemoteControlStop)IPSRequestTransport(@"pause");
        else if(event==UIEventSubtypeRemoteControlTogglePlayPause)IPSRequestToggle();
        else if(event==UIEventSubtypeRemoteControlNextTrack)IPSRequestTransport(@"next");
        return;
    }%orig;
}
%end

%hook YTImageView
- (void)setImage:(id)image animated:(BOOL)animated { if(IPSHoldActive() && [objc_getAssociatedObject(self,&IPSActualCoverKey) boolValue]){%orig(IPSPresentedImage,NO);return;}%orig; }
%end
%hook YTMMiniPlayerView
- (void)layoutSubviews {
    %orig;
    if(IPSHoldActive() && !IPSLocalBar.hidden && IPSVisibleNativeMini((UIView *)self,IPSLocalBar.window)){
        IPSLocalBar.forwardBodyTouches=YES;
        CGRect frame=[(UIView *)self convertRect:((UIView *)self).bounds toView:IPSLocalBar.window];
        if(!CGRectEqualToRect(IPSLocalBar.frame,frame))IPSLocalBar.frame=frame;
    }
}
%end
%hook YTMContentViewController
- (void)presentPromosheetWithEvent:(id)event { if(!IPSEnabled())%orig; }
%end
%hook YTMOverlayController
- (void)presentUpsellDialog:(id)dialog { if(!IPSEnabled())%orig; }
%end
%hook YTMAppDelegate
- (void)showUpsellAlertWithTitle:(id)title subtitle:(id)subtitle upgradeButtonTitle:(id)button upsellURLString:(id)url sourceApplication:(id)source { if(!IPSEnabled())%orig; }
%end
