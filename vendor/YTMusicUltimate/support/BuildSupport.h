// Original Sideloading.x calls MSHookMessageEx once in its delayed workaround.
// Route that call through the same runtime hook backend Logos emits for all
// other hooks in this standalone build. No extra Substrate binary is needed.
#import <UIKit/UIKit.h>
#import <Security/Security.h>
#import <objc/runtime.h>
static void _logos_register_hook(Class cls, SEL selector, IMP replacement, IMP *original);
#define MSHookMessageEx _logos_register_hook
