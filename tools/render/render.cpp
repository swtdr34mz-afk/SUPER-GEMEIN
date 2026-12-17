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
    int overlaps = 0;
    {
        auto t0 = std::chrono::steady_clock::now();
        SgProcessor proc;
        proc.setCurrentProgram(preset);
        double tProc = msSince(t0);
        t0 = std::chrono::steady_clock::now();
        SgEditor ed(proc);
        if (std::getenv("SG_SQ") != nullptr) sg_art::setHQ(false);   /* (the lighter graphics) */
        if (auto *sc = std::getenv("SG_SCENE")) { sg_art::setLight(sg_art::scene(juce::String(sc).getIntValue())); sg_art::releaseRendered(); sg_art::releaseToggles(); }
        double tEd = msSince(t0); t0 = std::chrono::steady_clock::now();
        auto &panel = ed.getPanel();
        panel.setTransform({});
        panel.shift = shift;
        if (argc > 5) proc.setValue(P_LAYER, juce::String(argv[5]).getFloatValue());
        {   /* the check: no print on print, no print on a control, no control on a control */
            auto pb = panel.printBoxes(), cb = panel.controlBoxes();
            int n = 0;
            auto hit = [&](const juce::Rectangle<float> &a, const juce::Rectangle<float> &b) { auto i = a.getIntersection(b); return i.getWidth() > 0.8f && i.getHeight() > 0.8f; };
            for (size_t i = 0; i < pb.size(); i++)
                for (size_t j = i + 1; j < pb.size(); j++)
                    if (hit(pb[i].first, pb[j].first)) { n++; std::cout << "overlap: print '" << pb[i].second << "' " << pb[i].first.toString() << " / print '" << pb[j].second << "' " << pb[j].first.toString() << "\n"; }
            for (auto &p : pb)
                for (auto &c : cb)
                    if (hit(p.first, c.first)) { n++; std::cout << "overlap: print '" << p.second << "' " << p.first.toString() << " / " << c.second << " " << c.first.toString() << "\n"; }
            for (size_t i = 0; i < cb.size(); i++)
                for (size_t j = i + 1; j < cb.size(); j++)
                    if (hit(cb[i].first, cb[j].first)) { n++; std::cout << "overlap: " << cb[i].second << " / " << cb[j].second << " " << cb[i].first.toString() << "\n"; }
            for (auto &p : pb)
                if (!juce::Rectangle<float>(4, 4, (float)sg_ui::Panel::W - 8, (float)sg_ui::Panel::H - 8).contains(p.first)) { n++; std::cout << "off the panel: '" << p.second << "'\n"; }
            std::cout << "overlaps: " << n << "\n";
            if (std::getenv("SG_DUMP")) {
                for (auto &p : pb) std::cout << "print '" << p.second << "' " << p.first.toString() << "\n";
                for (auto &z : panel.zoomSections()) std::cout << "zoom " << z.area.toString() << " title " << z.tab.toString() << "\n";
            }
            overlaps = n;
        }
        auto img = panel.createComponentSnapshot(panel.getLocalBounds(), true, scale);
        double tPaint = msSince(t0); t0 = std::chrono::steady_clock::now();
        panel.repaint();
        auto img2 = panel.createComponentSnapshot(panel.getLocalBounds(), true, scale);
        std::cout << "timing: processor " << (int)tProc << " ms, editor " << (int)tEd << " ms, first paint " << (int)tPaint
                  << " ms, second paint " << (int)msSince(t0) << " ms\n";
        juce::File f = juce::File::getCurrentWorkingDirectory().getChildFile(out);
        f.deleteFile();
        juce::FileOutputStream os(f);
        if (std::getenv("SG_EDITOR") != nullptr) {   /* (the whole window: the "?" and the Ko-fi cup over the panel too) */
            ed.setSize(sg_ui::Panel::W, sg_ui::Panel::H);
            panel.setTransform({});
            img = ed.createComponentSnapshot(ed.getLocalBounds(), true, scale);
        }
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
    return overlaps > 0 ? 2 : 0;
}
