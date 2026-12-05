// Detects UI freezes: when the GUI thread stops processing events for two
// seconds, its call stack is written to the log (function names come from
// easyMirror.pdb, shipped next to the exe), and the recovery time is logged too.
// Turns "the app froze" reports into the exact blocking call.
#pragma once

namespace pcm {

class UiWatchdog {
public:
    static void start();  // call on the GUI thread once QApplication exists
    static void stop();
};

}  // namespace pcm
