#include "../shared/jsruntime/TLinkJSUIForegroundDarwin.h"
// Syntax only with the physical-device SDK; no registration, activation or run.
void sdkV2UIForegroundSyntaxProbe(){
    using namespace TLinkJSSDK;
    UIBatch::Foreground::install("rootfull",[](Operation){return UIReady::Code::Unsupported;});
}
