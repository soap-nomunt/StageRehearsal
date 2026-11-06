#include "AudioCommands.h"

#include <algorithm>

namespace {

AudioTrackData* findTrack(FileData& data, const QString& id)
{
    for (AudioTrackData& track : data.timeline.audioTracks) {
        if (track.id == id)
            return &track;
    }
    return nullptr;
}

void sortClips(AudioTrackData& track)
{
    std::stable_sort(track.clips.begin(), track.clips.end(),
                     [](const AudioClipData& a, const AudioClipData& b) {
                         return a.start < b.start;
                     });
}

void ensureDuration(FileData& data, double end)
{
    if (end > data.timeline.duration)
        data.timeline.duration = end;
}

} // namespace

AddAudioTrackCommand::AddAudioTrackCommand(AudioTrackData track)
    : m_track(std::move(track))
{
}

void AddAudioTrackCommand::apply(FileData& data)
{
    data.timeline.audioTracks.append(m_track);
}

void AddAudioTrackCommand::revert(FileData& data)
{
    for (qsizetype i = 0; i < data.timeline.audioTracks.size(); ++i) {
        if (data.timeline.audioTracks.at(i).id == m_track.id) {
            data.timeline.audioTracks.removeAt(i);
            return;
        }
    }
}

RemoveAudioTrackCommand::RemoveAudioTrackCommand(QString trackId)
    : m_trackId(std::move(trackId))
{
}

void RemoveAudioTrackCommand::apply(FileData& data)
{
    if (!m_captured) {
        for (qsizetype i = 0; i < data.timeline.audioTracks.size(); ++i) {
            if (data.timeline.audioTracks.at(i).id == m_trackId) {
                m_index = static_cast<int>(i);
                m_removed = data.timeline.audioTracks.at(i);
                m_captured = true;
                break;
            }
        }
    }
    for (qsizetype i = 0; i < data.timeline.audioTracks.size(); ++i) {
        if (data.timeline.audioTracks.at(i).id == m_trackId) {
            data.timeline.audioTracks.removeAt(i);
            return;
        }
    }
}

void RemoveAudioTrackCommand::revert(FileData& data)
{
    if (!m_captured)
        return;
    const int index = std::clamp(m_index, 0,
                                 static_cast<int>(data.timeline.audioTracks.size()));
    data.timeline.audioTracks.insert(index, m_removed);
}

AddAudioClipCommand::AddAudioClipCommand(QString trackId, AudioClipData clip,
                                         std::optional<ResourceData> importedResource)
    : m_trackId(std::move(trackId))
    , m_clip(std::move(clip))
    , m_importedResource(std::move(importedResource))
{
}

void AddAudioClipCommand::apply(FileData& data)
{
    if (!m_captured) {
        m_oldDuration = data.timeline.duration;
        m_captured = true;
    }
    if (m_importedResource) {
        bool exists = false;
        for (const ResourceData& resource : data.resources)
            exists = exists || resource.id == m_importedResource->id;
        if (!exists)
            data.resources.append(*m_importedResource);
    }
    if (AudioTrackData* track = findTrack(data, m_trackId)) {
        track->clips.append(m_clip);
        sortClips(*track);
        ensureDuration(data, m_clip.end());
    }
}

void AddAudioClipCommand::revert(FileData& data)
{
    if (AudioTrackData* track = findTrack(data, m_trackId)) {
        for (qsizetype i = 0; i < track->clips.size(); ++i) {
            if (track->clips.at(i).id == m_clip.id) {
                track->clips.removeAt(i);
                break;
            }
        }
    }
    if (m_importedResource) {
        for (qsizetype i = 0; i < data.resources.size(); ++i) {
            if (data.resources.at(i).id == m_importedResource->id) {
                data.resources.removeAt(i);
                break;
            }
        }
    }
    if (m_captured)
        data.timeline.duration = m_oldDuration;
}

RemoveAudioClipCommand::RemoveAudioClipCommand(QString trackId, QString clipId)
    : m_trackId(std::move(trackId))
    , m_clipId(std::move(clipId))
{
}

void RemoveAudioClipCommand::apply(FileData& data)
{
    AudioTrackData* track = findTrack(data, m_trackId);
    if (!track)
        return;
    if (!m_captured) {
        for (qsizetype i = 0; i < track->clips.size(); ++i) {
            if (track->clips.at(i).id == m_clipId) {
                m_index = static_cast<int>(i);
                m_removed = track->clips.at(i);
                m_captured = true;
                break;
            }
        }
    }
    for (qsizetype i = 0; i < track->clips.size(); ++i) {
        if (track->clips.at(i).id == m_clipId) {
            track->clips.removeAt(i);
            return;
        }
    }
}

void RemoveAudioClipCommand::revert(FileData& data)
{
    if (!m_captured)
        return;
    AudioTrackData* track = findTrack(data, m_trackId);
    if (!track)
        return;
    const int index = std::clamp(m_index, 0, static_cast<int>(track->clips.size()));
    track->clips.insert(index, m_removed);
}

UpdateAudioClipCommand::UpdateAudioClipCommand(QString trackId, AudioClipData clip)
    : m_trackId(std::move(trackId))
    , m_clip(std::move(clip))
{
}

void UpdateAudioClipCommand::apply(FileData& data)
{
    AudioTrackData* track = findTrack(data, m_trackId);
    if (!track)
        return;
    if (!m_captured) {
        m_oldDuration = data.timeline.duration;
    }
    for (AudioClipData& clip : track->clips) {
        if (clip.id != m_clip.id)
            continue;
        if (!m_captured) {
            m_previous = clip;
            m_captured = true;
        }
        clip = m_clip;
        sortClips(*track);
        ensureDuration(data, m_clip.end());
        return;
    }
}

void UpdateAudioClipCommand::revert(FileData& data)
{
    if (!m_captured)
        return;
    if (AudioTrackData* track = findTrack(data, m_trackId)) {
        for (AudioClipData& clip : track->clips) {
            if (clip.id == m_clip.id) {
                clip = m_previous;
                sortClips(*track);
                break;
            }
        }
    }
    data.timeline.duration = m_oldDuration;
}
