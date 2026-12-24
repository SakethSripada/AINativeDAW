#pragma once

#include "sampled/SfzText.h"

namespace daw::sampled
{
struct KitKey { int key; std::string name; };           // 36, "kick"

/** The drums of a kit that are laid out as most are, what people ask for most first. Marching and
    orchestral drums have other layouts and lack some of these, so nothing is said about them. */
std::vector<KitKey> kitKeys (const SfzSound&);
}
