#import "LogViewController.h"
#import "TLinkScriptLogReader.h"

@implementation LogViewController
- (void)viewDidLoad {
    [super viewDidLoad];
    UIRefreshControl *refresh = [[UIRefreshControl alloc] init];
    [refresh addTarget:self action:@selector(refreshLog:) forControlEvents:UIControlEventValueChanged];
    self.textView.alwaysBounceVertical = YES;
    self.textView.refreshControl = refresh;
    for (UIView *view in self.view.subviews) if ([view isKindOfClass:UINavigationBar.class]) {
        UINavigationBar *bar = (UINavigationBar *)view;
        bar.topItem.leftBarButtonItem.title = @"Clear View";
    }
    [self refrshTextView];
}
- (void)refreshLog:(UIRefreshControl *)sender {
    [self refrshTextView];
    [sender endRefreshing];
}
- (void)refrshTextView {
    NSDictionary *snapshot = TLinkScriptLogSnapshot(@"/var/mobile/Library/TLinkauto", self.scriptBundlePath);
    self.textView.text = snapshot[@"text"];
}
- (IBAction)clearButtonClick:(id)sender {
    (void)sender;
    self.textView.text = @"View cleared. Pull down to reload the script log.";
}
- (IBAction)doneButtonClick:(id)sender {
    (void)sender;
    [self dismissViewControllerAnimated:YES completion:nil];
}
@end
