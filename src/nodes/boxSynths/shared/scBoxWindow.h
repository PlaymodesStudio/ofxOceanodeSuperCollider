//
//  scBoxWindow.h
//  ofxOceanodeSuperCollider
//
//  A box synth's window (and its snapshot manager) is always in front: while
//  it floats it is an OS window of its own, kept above the application's, so
//  a click on the canvas or any other window does not send it behind them.
//  Only closing it hides it. Docked, it is a tab like any other.
//  (As the timeline's morph and piano roll windows.)
//
//  Call right before the window's ImGui::Begin.
//

#ifndef scBoxWindow_h
#define scBoxWindow_h

#include "imgui.h"

inline void scBoxWindowOnTop() {
    static ImGuiWindowClass floating;
    floating.ViewportFlagsOverrideSet = ImGuiViewportFlags_TopMost | ImGuiViewportFlags_NoAutoMerge;
    ImGui::SetNextWindowClass(&floating);
}

#endif /* scBoxWindow_h */
