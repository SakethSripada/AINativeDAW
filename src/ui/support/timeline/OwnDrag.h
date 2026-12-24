#pragma once

#include "ui/support/CanvasDrag.h"

namespace daw::ui
{
/** A drag that its component carries out itself, for components with only one or two kinds. */
class OwnDrag final : public CanvasDrag
{
public:
    struct Parts
    {
        std::function<void (const juce::MouseEvent&)> move;
        std::function<void()> finish, abandon;
        std::function<Edges()> edges;                   // which ways the view may scroll below it
        std::function<void (const juce::MouseEvent&)> pass = nullptr;
    };

    explicit OwnDrag (Parts p) : parts (std::move (p)) {}
    ~OwnDrag() override                               { if (! isFinished) parts.abandon(); }

    void move (const juce::MouseEvent& e) override      { parts.move (e); }
    void pass (const juce::MouseEvent& e) override      { if (parts.pass) parts.pass (e); }
    void finish() override                              { isFinished = true; parts.finish(); }
    Edges edges() const override                        { return parts.edges(); }

private:
    Parts parts;
    bool isFinished = false;
};
}
