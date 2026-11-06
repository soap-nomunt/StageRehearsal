#pragma once

#include "Commands.h"

#include <optional>

class AddAudioTrackCommand : public Command {
public:
    explicit AddAudioTrackCommand(AudioTrackData track);

    void apply(FileData& data) override;
    void revert(FileData& data) override;

private:
    AudioTrackData m_track;
};

class RemoveAudioTrackCommand : public Command {
public:
    explicit RemoveAudioTrackCommand(QString trackId);

    void apply(FileData& data) override;
    void revert(FileData& data) override;

private:
    QString m_trackId;
    AudioTrackData m_removed;
    int m_index = -1;
    bool m_captured = false;
};

class AddAudioClipCommand : public Command {
public:
    AddAudioClipCommand(QString trackId, AudioClipData clip,
                        std::optional<ResourceData> importedResource = std::nullopt);

    void apply(FileData& data) override;
    void revert(FileData& data) override;

private:
    QString m_trackId;
    AudioClipData m_clip;
    std::optional<ResourceData> m_importedResource;
    double m_oldDuration = 0.0;
    bool m_captured = false;
};

class RemoveAudioClipCommand : public Command {
public:
    RemoveAudioClipCommand(QString trackId, QString clipId);

    void apply(FileData& data) override;
    void revert(FileData& data) override;

private:
    QString m_trackId;
    QString m_clipId;
    AudioClipData m_removed;
    int m_index = -1;
    bool m_captured = false;
};

class UpdateAudioClipCommand : public Command {
public:
    UpdateAudioClipCommand(QString trackId, AudioClipData clip);

    void apply(FileData& data) override;
    void revert(FileData& data) override;

private:
    QString m_trackId;
    AudioClipData m_clip;
    AudioClipData m_previous;
    double m_oldDuration = 0.0;
    bool m_captured = false;
};
