#pragma once
#import <UIKit/UIKit.h>

// Explicit manual TestHost panel only. No daemon, production SDK host or
// automatic test on application launch.
UIViewController *THCreateUIReadinessPanel(void);
