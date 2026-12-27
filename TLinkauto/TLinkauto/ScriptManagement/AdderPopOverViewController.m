//
//  AdderPopOverViewController.m
//  TLinkauto
//
//  Created by Jason on 2021/1/16.
//

#import "AdderPopOverViewController.h"
#import "Util.h"
#import "../../../shared/jsruntime/TLinkJSBundleTemplate.h"
#import "../../../shared/jsruntime/TLinkJSExamplesImport.h"
#import "../../../stream-app/app/LicenseLifecycleCoordinator.h"
#import "../Config.h"

@interface AdderPopOverViewController ()
- (BOOL)isSDKExamplesRoot;
- (void)submitSDKExamplesImport;
@end

@implementation AdderPopOverViewController
{
    NSString *currentFolder;
    ScriptListViewController *upperLevel;
    UIButton *sdkExamplesImportButton;
    BOOL sdkExamplesImportInFlight;
}


- (UIModalPresentationStyle) adaptivePresentationStyleForPresentationController: (UIPresentationController * ) controller {
    return UIModalPresentationNone;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.preferredContentSize = CGSizeMake(300, [self isSDKExamplesRoot] ? 150 : 100);
    if ([self isSDKExamplesRoot]) {
        sdkExamplesImportButton = [UIButton buttonWithType:UIButtonTypeSystem];
        sdkExamplesImportButton.translatesAutoresizingMaskIntoConstraints = NO;
        [sdkExamplesImportButton setTitle:@"Import SDK v2 Examples" forState:UIControlStateNormal];
        sdkExamplesImportButton.titleLabel.font = [UIFont systemFontOfSize:17];
        sdkExamplesImportButton.accessibilityLabel = @"Import SDK v2 Examples";
        [sdkExamplesImportButton addTarget:self action:@selector(confirmSDKExamplesImport:) forControlEvents:UIControlEventTouchUpInside];
        [self.view addSubview:sdkExamplesImportButton];
        UILayoutGuide *safe = self.view.safeAreaLayoutGuide;
        [NSLayoutConstraint activateConstraints:@[
            [sdkExamplesImportButton.topAnchor constraintEqualToAnchor:safe.topAnchor constant:100],
            [sdkExamplesImportButton.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor],
            [sdkExamplesImportButton.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
            [sdkExamplesImportButton.heightAnchor constraintEqualToConstant:50]
        ]];
    }
}

- (void)setFolder:(NSString*)path {
    currentFolder = [path stringByStandardizingPath];
}

- (void)setUpperLevelViewController:(ScriptListViewController*)vc{
    upperLevel = vc;
}

- (BOOL)isSDKExamplesRoot {
    return currentFolder && [currentFolder isEqualToString:[SCRIPTS_PATH stringByStandardizingPath]];
}

- (void)showSDKExamplesImportResult:(NSDictionary *)result {
    if (!self.viewIfLoaded.window || self.isBeingDismissed) return;
    [Util showAlertBoxWithOneOption:self title:@"Import SDK v2 Examples"
                              message:TLinkJSExamplesImportMessage(result) buttonString:@"OK"];
}

- (void)confirmSDKExamplesImport:(id)sender {
    (void)sender;
    if (![self isSDKExamplesRoot] || sdkExamplesImportInFlight) return;
    if (!TLinkJSExamplesImportAvailable()) {
        [self showSDKExamplesImportResult:@{@"code":@"unsupported"}];
        return;
    }
    UIAlertController *confirm = [UIAlertController alertControllerWithTitle:@"Import SDK v2 Examples"
        message:@"Copy the packaged examples into a new SDK v2 Examples folder. Existing files will not be merged or replaced, and nothing will run."
        preferredStyle:UIAlertControllerStyleAlert];
    [confirm addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    __weak AdderPopOverViewController *weakSelf = self;
    [confirm addAction:[UIAlertAction actionWithTitle:@"Import" style:UIAlertActionStyleDefault handler:^(__unused UIAlertAction *action) {
        [weakSelf submitSDKExamplesImport];
    }]];
    [self presentViewController:confirm animated:YES completion:nil];
}

- (void)submitSDKExamplesImport {
    if (![self isSDKExamplesRoot] || sdkExamplesImportInFlight || !self.viewIfLoaded.window || self.isBeingDismissed) return;
    NSString *licenseError = nil;
    if (![[SCLicenseLifecycleCoordinator sharedCoordinator] cachedFeatureAllowed:@"script" reason:&licenseError]) {
        [Util showAlertBoxWithOneOption:self title:@"License Required"
            message:[licenseError isEqualToString:@"license_status_loading"] ? @"License status is loading. Please try again."
                : @"The script feature is not enabled by this license." buttonString:@"OK"];
        return;
    }
    if (!TLinkJSExamplesImportAvailable()) {
        [self showSDKExamplesImportResult:@{@"code":@"unsupported"}];
        return;
    }
    sdkExamplesImportInFlight = YES;
    sdkExamplesImportButton.enabled = NO;
    __weak AdderPopOverViewController *weakSelf = self;
    __weak ScriptListViewController *weakList = upperLevel;
    BOOL submitted = TLinkJSExamplesImportSubmit(^(NSDictionary *result) {
        AdderPopOverViewController *owner = weakSelf;
        ScriptListViewController *list = weakList;
        NSString *code = result[@"code"];
        if ([code isEqualToString:@"ok"] || [code isEqualToString:@"outcome_uncertain"]) {
            if (list.viewIfLoaded.window && !list.isBeingDismissed) [list refreshTable];
        }
        if (!owner) return;
        owner->sdkExamplesImportInFlight = NO;
        owner->sdkExamplesImportButton.enabled = YES;
        [owner showSDKExamplesImportResult:result];
    });
    if (!submitted) {
        sdkExamplesImportInFlight = NO;
        sdkExamplesImportButton.enabled = YES;
        [self showSDKExamplesImportResult:@{@"code":@"busy"}];
    }
}

- (IBAction)createScriptButtonClick:(id)sender {
    if (!self->currentFolder)
    {
        [Util showAlertBoxWithOneOption:self title:NSLocalizedString(@"error", nil) message:NSLocalizedString(@"createScriptPathNotSet", nil) buttonString:@"OK"];
        return;
    }
    
    UIAlertController *alert = [UIAlertController alertControllerWithTitle:@"Script Name"
                                                                    message:@"Please enter the script name"
                                                             preferredStyle:UIAlertControllerStyleAlert];

    UIAlertAction *submit = [UIAlertAction actionWithTitle:@"Submit" style:UIAlertActionStyleDefault
                                                   handler:^(UIAlertAction * action) {
                                                       if (alert.textFields.count > 0) {
                                                           UITextField *textField = [alert.textFields firstObject];
                                                           if ([textField.text length] != 0)
                                                           {
                                                               // create folder
                                                               BOOL isDir;
                                                               NSError *err = nil;
                                                               NSFileManager *fileManager= [NSFileManager defaultManager];
                                                                NSString* folderToAddPath = [self->currentFolder stringByAppendingPathComponent:[NSString stringWithFormat:@"%@.tl", textField.text]];
                                                               if([fileManager fileExistsAtPath:folderToAddPath isDirectory:&isDir] && isDir)
                                                               {
                                                                   [Util showAlertBoxWithOneOption:self title:NSLocalizedString(@"error", nil) message:NSLocalizedString(@"createScriptAlreadyExists", nil) buttonString:@"OK"];
                                                               }
                                                               else
                                                               {
                                                                   [fileManager createDirectoryAtPath:folderToAddPath withIntermediateDirectories:YES attributes:nil error:&err];
                                                                   if (err)
                                                                   {
                                                                       [Util showAlertBoxWithOneOption:self title:NSLocalizedString(@"error", nil) message:[NSString stringWithFormat:@"%@%@", NSLocalizedString(@"createScriptFailed", nil), err] buttonString:@"OK"];
                                                                   }
                                                                   
                                                                    // add plist file
                                                                    NSDictionary *scriptInfo = @{@"Entry": TLinkJSSDKTemplateEntry(), @"FrontApp": @"", @"Orientation": @"1"};
                                                                    NSString *plistPath = [folderToAddPath stringByAppendingPathComponent:@"info.plist"];
                                                                    [scriptInfo writeToFile:plistPath atomically:YES];

                                                                    NSDictionary *manifest = TLinkJSSDKTemplateManifest(textField.text);
                                                                    NSData *manifestData = [NSJSONSerialization dataWithJSONObject:manifest options:NSJSONWritingPrettyPrinted error:&err];
                                                                    if (manifestData) {
                                                                        NSString *manifestPath = [folderToAddPath stringByAppendingPathComponent:@"manifest.json"];
                                                                        [manifestData writeToFile:manifestPath atomically:YES];
                                                                    }

                                                                    // add JavaScript file
                                                                    NSString *initContent = TLinkJSSDKTemplateSource();

                                                                    [initContent writeToFile:[folderToAddPath stringByAppendingPathComponent:manifest[@"entry"]] atomically:YES encoding:NSUTF8StringEncoding error:&err];
                                                                   if (err)
                                                                   {
                                                                       [Util showAlertBoxWithOneOption:self title:NSLocalizedString(@"error", nil) message:[NSString stringWithFormat:@"%@%@", NSLocalizedString(@"createScriptFailed", nil), err] buttonString:@"OK"];
                                                                   }
                                                                   dispatch_async(dispatch_get_main_queue(), ^{
                                                                       [self->upperLevel refreshTable];
                                                                   });
                                                               }
                                                               
                                                           }
                                                           else
                                                           {
                                                               [Util showAlertBoxWithOneOption:self title:NSLocalizedString(@"error", nil) message:NSLocalizedString(@"createScriptEmptyName", nil) buttonString:@"OK"];
                                                           }
                                                       }
                                                   }];
    UIAlertAction *cancel = [UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleDefault
                                                   handler:^(UIAlertAction * action) {}];

    [alert addAction:cancel];
    [alert addAction:submit];

    [alert addTextFieldWithConfigurationHandler:^(UITextField *textField) {
        //textField.placeholder = @""; // if needs
    }];

    [self presentViewController:alert animated:YES completion:nil];
    
    
}

- (IBAction)createFolderButtonClick:(id)sender {
    if (!self->currentFolder)
    {
        [Util showAlertBoxWithOneOption:self title:NSLocalizedString(@"error", nil) message:NSLocalizedString(@"createFolderPathNotSet", nil) buttonString:@"OK"];
        return;
    }
    
    UIAlertController *alert = [UIAlertController alertControllerWithTitle:@"Folder Name"
                                                                    message:@"Please enter the folder name"
                                                             preferredStyle:UIAlertControllerStyleAlert];

    UIAlertAction *submit = [UIAlertAction actionWithTitle:@"Submit" style:UIAlertActionStyleDefault
                                                   handler:^(UIAlertAction * action) {
                                                       if (alert.textFields.count > 0) {
                                                           UITextField *textField = [alert.textFields firstObject];
                                                           if ([textField.text length] != 0)
                                                           {

                                                               // create folder
                                                               BOOL isDir;
                                                               NSError *err = nil;
                                                               NSFileManager *fileManager= [NSFileManager defaultManager];
                                                               NSString* folderToAddPath = [self->currentFolder stringByAppendingPathComponent:textField.text];
                                                               if([fileManager fileExistsAtPath:folderToAddPath isDirectory:&isDir] && isDir)
                                                               {
                                                                   [Util showAlertBoxWithOneOption:self title:NSLocalizedString(@"error", nil) message:NSLocalizedString(@"createFolderAlreadyExists", nil) buttonString:@"OK"];
                                                               }
                                                               else
                                                               {
                                                                   [fileManager createDirectoryAtPath:folderToAddPath withIntermediateDirectories:YES attributes:nil error:&err];
                                                                   if (err)
                                                                   {
                                                                       [Util showAlertBoxWithOneOption:self title:NSLocalizedString(@"error", nil) message:[NSString stringWithFormat:@"%@%@", NSLocalizedString(@"createFolderFailed", nil), err] buttonString:@"OK"];
                                                                   }
                                                                   dispatch_async(dispatch_get_main_queue(), ^{
                                                                       [self->upperLevel refreshTable];
                                                                   });
                                                               }
                                                               
                                                           }
                                                           else
                                                           {
                                                               [Util showAlertBoxWithOneOption:self title:NSLocalizedString(@"error", nil) message:NSLocalizedString(@"createFolderEmptyName", nil) buttonString:@"OK"];
                                                           }
                                                       }
                                                   }];
    UIAlertAction *cancel = [UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleDefault
                                                   handler:^(UIAlertAction * action) {}];

    [alert addAction:cancel];
    [alert addAction:submit];

    [alert addTextFieldWithConfigurationHandler:^(UITextField *textField) {
        //textField.placeholder = @""; // if needs
    }];

    [self presentViewController:alert animated:YES completion:nil];
}
@end
