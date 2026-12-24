#pragma once

#include "base/Result.h"
#include "model/ClipIndex.h"
#include "model/Ids.h"
#include "model/Ref.h"
#include "notation/BarMap.h"
#include <tracktion_engine/tracktion_engine.h>

namespace daw
{
namespace te = tracktion;

/** An open project: a Tracktion edit plus the names and rules this application adds.

    Reading is free for anyone on the message thread. Changes belong in commands,
    which run inside a Session. */
class Project
{
public:
    /** The edit must have been made with this application's engine. */
    explicit Project (std::unique_ptr<te::Edit>);
    ~Project();

    te::Edit& edit() const              { return *content; }
    juce::UndoManager& undo() const     { return content->getUndoManager(); }

    /** A second project with the same content that never plays or loads third-party
        plugins. Commands run on it exactly as they would here. */
    std::unique_ptr<Project> createCopyForChecking() const;
    bool isCopyForChecking() const      { return ! content->shouldLoadPlugins(); }

    //==============================================================================
    /** Gives a newly created object its permanent number. */
    Ref assignRef (juce::ValueTree, Kind);

    /** The last number given to each kind, for work that is taken back before it counts. */
    juce::NamedValueSet refCounters() const;
    void setRefCounters (const juce::NamedValueSet&);

    static int numberOf (const juce::ValueTree& tree)       { return tree[ids::ref]; }

    /** Finds an object by ref ("t3") or by name. Names only have to be unique among the
        kinds that are wanted. When any will do, a track wins over its devices and patterns,
        which often have the same name. */
    Result<Ref> find (const std::string& refOrName, std::initializer_list<Kind> wanted = {}) const;
    bool exists (Ref) const;
    std::string nameOf (Ref) const;

    //==============================================================================
    /** Every audio and group track in display order, parents before children. */
    std::vector<te::Track*> tracks() const;
    te::Track* track (int number) const;
    static bool isGroup (const te::Track&);
    static int rootPitch (const te::Track&);

    /** The tracks that receive notes when a pattern belongs to this track: itself, or
        every audio track inside a group. */
    static std::vector<te::AudioTrack*> channelsOf (te::Track&);

    /** Works for tracks, groups and the master. */
    te::VolumeAndPanPlugin* volumeOf (Ref) const;
    te::PluginList* deviceListOf (Ref) const;

    /** Where a fader was set, in decibels, and its pan from -1 to 1. What a modulator or a curve makes of
        them at the moment isn't something the user chose, and must not be written back. */
    static double levelOf (const te::VolumeAndPanPlugin& fader)     { return te::volumeFaderPositionToDB (fader.volParam->getCurrentExplicitValue()); }
    static double panOf (const te::VolumeAndPanPlugin& fader)       { return fader.panParam->getCurrentExplicitValue(); }

    /** Devices the user put there, without the fader and meter that every track has. */
    std::vector<te::Plugin*> devicesOn (Ref) const;

    /** Its sends, which have device numbers too. */
    std::vector<te::AuxSendPlugin*> sendsOn (Ref) const;

    /** The number of the track a send goes to. Each track that receives listens on its own number. */
    static int targetOf (const te::AuxSendPlugin& send)     { return send.getBusNumber(); }

    te::Plugin* device (int number) const;

    /** The engine's clips with this number: one of audio, or one for each lane of a note clip. */
    std::vector<te::Clip*> clipsNumbered (int number) const     { return clipIndex->find (number); }

    /** The LFOs, envelopes and so on that sit on a track, group or master. */
    std::vector<te::Modifier*> modulatorsOn (Ref) const;
    std::vector<te::Modifier*> modulators() const;
    te::Modifier* modulator (int number) const;

    /** The device or modulator, as something with parameters. */
    te::AutomatableEditItem* parameterOwner (Ref) const;

    //==============================================================================
    notation::BarMap bars() const;

    /** The length of the first bar. Later ones can be longer or shorter. */
    notation::Ticks ticksPerBar() const;
    notation::Ticks toTicks (const notation::Position&) const;
    notation::Position toPosition (notation::Ticks) const;

private:
    std::unique_ptr<te::Edit> content;
    te::Edit::UndoTransactionInhibitor noTimedTransactions;     // Session decides where undo steps begin

    struct PlaybackUpdater;
    std::unique_ptr<PlaybackUpdater> playbackUpdater;
    std::unique_ptr<ClipIndex> clipIndex;

    void assignMissingRefs();
};
}
