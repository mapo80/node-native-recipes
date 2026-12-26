#import <UIKit/UIKit.h>
#include <cstdio>
#include "../embed.h"

@interface Host : UIResponder <UIApplicationDelegate>
@property(nonatomic,strong) UIWindow *window;
@end
@implementation Host
- (BOOL)application:(UIApplication *)application didFinishLaunchingWithOptions:(NSDictionary *)options {
    self.window = [[UIWindow alloc] initWithFrame:UIScreen.mainScreen.bounds];
    UIViewController *controller = [UIViewController new];
    self.window.rootViewController = controller;
    UILabel *label = [[UILabel alloc] initWithFrame:controller.view.bounds];
    label.autoresizingMask = UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
    label.numberOfLines = 0;
    label.backgroundColor = [UIColor systemBackgroundColor];
    label.font = [UIFont monospacedSystemFontOfSize:15 weight:UIFontWeightMedium];
    label.text = @"Starting worker…";
    label.textAlignment = NSTextAlignmentCenter;
    [controller.view addSubview:label];
    [self.window makeKeyAndVisible];
    NSString *bundle = NSBundle.mainBundle.bundlePath;
    NSString *data = [NSFileManager.defaultManager URLForDirectory:NSApplicationSupportDirectory inDomain:NSUserDomainMask appropriateForURL:nil create:YES error:nil].path;
    if (!data) { label.text = @"No writable folder"; return YES; }
    NSString *path = [data stringByAppendingPathComponent:@"result.json"];
    [NSFileManager.defaultManager removeItemAtPath:path error:nil];
    // Node owns its event loop. UIKit stays on the main thread.
    NSThread *nodeThread = [[NSThread alloc] initWithBlock:^{
        @autoreleasepool {
            setvbuf(stdout, nullptr, _IOLBF, 0);
            std::string base = bundle.UTF8String;
            int code = runExample(base + "/sample", base + "/Frameworks/Counter.framework/Counter", path.UTF8String);
            NSString *text = [NSString stringWithContentsOfFile:path encoding:NSUTF8StringEncoding error:nil];
            dispatch_async(dispatch_get_main_queue(), ^{
                label.text = code == 0 && text ? text : [NSString stringWithFormat:@"Node stopped (%d)",code];
            });
        }
    }];
    nodeThread.stackSize = 8 * 1024 * 1024;
    [nodeThread start];
    return YES;
}
@end
int main(int argc, char **argv) {
    @autoreleasepool { return UIApplicationMain(argc, argv, nil, NSStringFromClass(Host.class)); }
}
