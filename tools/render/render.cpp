/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SUPER GEMEIN) */
/* The panel as a picture (for the README, the website and checking the look without a DAW):
 *   sg_render out.png [performance number] [scale] [shift] [layer]                                                   */
#include "../../src/PluginEditor.h"
#include <iostream>
#include <chrono>
#include <cstdlib>
static double msSince(std::chrono::steady_clock::time_point t) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }

int main(int argc, char **argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::String out = argc > 1 ? argv[1] : "panel.png";
    int preset = argc > 2 ? juce::String(argv[2]).getIntValue() : 0;
    float scale = argc > 3 ? juce::String(argv[3]).getFloatValue() : 1.0f;
    bool shift = argc > 4 && juce::String(argv[4]) == "shift";
    {
        auto t0 = std::chrono::steady_clock::now();
        SgProcessor proc;
        proc.setCurrentProgram(preset);
        double tProc = msSince(t0);
        t0 = std::chrono::steady_clock::now();
        SgEditor ed(proc);
        double tEd = msSince(t0); t0 = std::chrono::steady_clock::now();
        auto &panel = ed.getPanel();
        panel.setTransform({});
        panel.shift = shift;
        if (argc > 5) proc.setValue(P_LAYER, juce::String(argv[5]).getFloatValue());
        auto img = panel.createComponentSnapshot(panel.getLocalBounds(), true, scale);
        double tPaint = msSince(t0); t0 = std::chrono::steady_clock::now();
        panel.repaint();
        auto img2 = panel.createComponentSnapshot(panel.getLocalBounds(), true, scale);
        std::cout << "timing: processor " << (int)tProc << " ms, editor " << (int)tEd << " ms, first paint " << (int)tPaint
                  << " ms, second paint " << (int)msSince(t0) << " ms\n";
        juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(out);
        f.deleteFile();
        juce::FileOutputStream os(f);
        juce::PNGImageFormat png;
        if (!png.writeImageToStream(img, os)) { std::cerr << "could not write " << out << "\n"; return 1; }
        {   /* (the window closed and opened again) */
            ed.setVisible(false);
            auto t1 = std::chrono::steady_clock::now();
            SgEditor again(proc);
            auto img3 = again.getPanel().createComponentSnapshot(again.getPanel().getLocalBounds(), true, scale);
            std::cout << "timing: reopened " << (int)msSince(t1) << " ms\n";
        }
        std::cout << "wrote " << out << " (" << img.getWidth() << " x " << img.getHeight() << ")\n";
    }
    return 0;
}
