#include "ui/shell/layout/Layout.h"
#include <sstream>

/** A layout as a few lines that can be read in a report and compared in a test:

        main row(library:280 column(song steps+notes*+sound+mixer:440))
        closed proposals edge right:268
        closed history tab 1 proposals
        window history open 100 80 400 600

    "+" joins tabs, "*" marks the chosen one, "-" a folded group, and ":" comes before the size. */
namespace daw::ui::layout
{
namespace
{
constexpr const char* sideNames[] { "left", "right", "top", "bottom" };

void write (std::ostream& out, const Node& n)
{
    if (n.kind == Node::Kind::tabs)
    {
        for (std::size_t i = 0; i < n.views.size(); ++i)
            out << (i > 0 ? "+" : "") << infoOf (n.views[i]).name << (n.views.size() > 1 && (int) i == n.current ? "*" : "");
        if (n.isFolded) out << "-";
    }
    else
    {
        out << (n.kind == Node::Kind::row ? "row(" : "column(");
        for (std::size_t i = 0; i < n.children.size(); ++i)
        {
            if (i > 0) out << " ";
            write (out, n.children[i]);
        }
        out << ")";
    }

    if (n.size > 0) out << ":" << n.size;
}

struct Reader
{
    std::string_view text;
    std::uint32_t& seen;                // views that have a place already
    std::size_t at = 0;
    bool isWrong = false;

    void space()                    { while (at < text.size() && text[at] == ' ') ++at; }

    bool take (char c)
    {
        if (at >= text.size() || text[at] != c) return false;
        ++at;
        return true;
    }

    std::string word()
    {
        std::string w;
        while (at < text.size() && ((text[at] >= 'a' && text[at] <= 'z') || (text[at] >= '0' && text[at] <= '9' && ! w.empty()))) w += text[at++];
        return w;
    }

    int number()
    {
        const bool isNegative = take ('-');
        int n = 0, digits = 0;
        for (; at < text.size() && text[at] >= '0' && text[at] <= '9' && digits < 6; ++digits) n = n * 10 + (text[at++] - '0');
        if (digits == 0) isWrong = true;
        return isNegative ? -n : n;
    }

    std::optional<View> view (bool isPlaced)
    {
        const auto name = word();
        for (int i = 0; i < numViews; ++i)
            if (name == infoOf ((View) i).name)
            {
                if (isPlaced)
                {
                    if ((seen & (1u << i)) != 0) isWrong = true;        // each view is in one place
                    seen |= 1u << i;
                }
                return (View) i;
            }

        isWrong = true;
        return {};
    }

    Node node (int depth = 0)
    {
        Node n;
        space();
        const auto start = at;
        const auto name = word();
        if (depth > 8) isWrong = true;

        if (! isWrong && (name == "row" || name == "column") && take ('('))
        {
            n.kind = name == "row" ? Node::Kind::row : Node::Kind::column;
            for (space(); ! isWrong && ! take (')'); space())
            {
                if (at >= text.size()) isWrong = true;
                else n.children.push_back (node (depth + 1));
            }
        }
        else
        {
            at = start;
            do
            {
                if (const auto v = view (true)) n.views.push_back (*v);
                if (take ('*')) n.current = (int) n.views.size() - 1;
            }
            while (! isWrong && take ('+'));
            n.isFolded = take ('-');
        }

        if (take (':')) n.size = juce::jmax (0, number());
        return n;
    }

    Side side()
    {
        const auto name = word();
        for (int i = 0; i < 4; ++i) if (name == sideNames[i]) return (Side) i;
        isWrong = true;
        return Side::left;
    }

    OwnWindow window()
    {
        OwnWindow w { View::song, {} };
        if (const auto v = view (false)) w.view = *v;
        space();
        const auto state = word();
        if (state != "docked" && state != "open" && state != "closed") isWrong = true;
        w.isDetached = state != "docked";
        w.isOpen = state == "open";
        int numbers[4];
        for (auto& n : numbers) { space(); n = number(); }
        w.bounds = { numbers[0], numbers[1], juce::jmax (0, numbers[2]), juce::jmax (0, numbers[3]) };
        return w;
    }

    Place place()
    {
        Place p;
        space();
        const auto kind = word();
        space();

        if (kind == "tab")          { p.index = number(); space(); p.anchor = view (false); }
        else if (kind == "beside")  { p.kind = Place::Kind::beside; p.side = side(); space(); p.anchor = view (false); }
        else if (kind == "edge")    { p.kind = Place::Kind::edge; p.side = side(); }
        else isWrong = true;

        if (take (':')) p.size = juce::jmax (0, number());
        return p;
    }
};
}

std::string Layout::toText() const
{
    std::ostringstream out;
    out << "main ";
    write (out, main);

    for (auto& [view, home] : closed)
    {
        out << "\nclosed " << infoOf (view).name << " ";
        const auto* anchor = infoOf (home.anchor.value_or (View::song)).name;
        switch (home.kind)
        {
            case Place::Kind::tab:      out << "tab " << home.index << " " << anchor; break;
            case Place::Kind::beside:   out << "beside " << sideNames[(int) home.side] << " " << anchor; break;
            case Place::Kind::edge:     out << "edge " << sideNames[(int) home.side]; break;
        }
        if (home.size >= 0) out << ":" << home.size;
    }

    for (auto& w : windows)
        out << "\nwindow " << infoOf (w.view).name << (! w.isDetached ? " docked " : w.isOpen ? " open " : " closed ")
            << w.bounds.getX() << " " << w.bounds.getY() << " " << w.bounds.getWidth() << " " << w.bounds.getHeight();

    if (maximized) out << "\nmaximized " << infoOf (*maximized).name;
    return out.str();
}

std::optional<Layout> Layout::parse (const std::string& text)
{
    Layout l;
    std::istringstream lines (text);
    std::uint32_t seen = 0;
    bool hasMain = false;

    for (std::string line; std::getline (lines, line);)
    {
        if (line.ends_with ('\r')) line.pop_back();
        Reader r { line, seen };
        const auto what = r.word();
        r.space();
        if (what == "main" && ! hasMain)    { l.main = r.node(); hasMain = true; }
        else if (what == "closed")          { if (const auto v = r.view (true)) l.closed.push_back ({ *v, r.place() }); }
        else if (what == "window")          l.windows.push_back (r.window());
        else if (what == "maximized")       l.maximized = r.view (false);
        else return {};
        r.space();
        if (r.isWrong || r.at != line.size()) return {};
    }

    l.tidy();
    if (l.main.isEmpty()) return {};
    for (auto& w : l.windows) if (l.isOpen (w.view)) w.isDetached = w.isOpen = false;      // it can't be in two places
    if (l.maximized && ! l.isOpen (*l.maximized)) l.maximized.reset();
    if (l.maximized) l.open (*l.maximized);
    return l;
}
}
