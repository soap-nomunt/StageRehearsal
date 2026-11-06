#include "TimelineAudioPlayer.h"

#include "TimelinePlayer.h"
#include "data/ResourceFiles.h"
#include "data/RuntimeData.h"

#include <QAudioOutput>
#include <QFileInfo>
#include <QMediaPlayer>
#include <QSet>
#include <QUrl>

TimelineAudioPlayer::TimelineAudioPlayer(RuntimeData* runtimeData,
                                         TimelinePlayer* timelinePlayer, QObject* parent)
    : QObject(parent)
    , m_runtimeData(runtimeData)
    , m_timelinePlayer(timelinePlayer)
{
    connect(m_timelinePlayer, &TimelinePlayer::currentTimeChanged,
            this, [this](double) { synchronize(false); });
    connect(m_timelinePlayer, &TimelinePlayer::seeked,
            this, [this](double) { synchronize(true); });
    connect(m_timelinePlayer, &TimelinePlayer::playingChanged,
            this, [this](bool) { synchronize(true); });
    connect(m_timelinePlayer, &TimelinePlayer::speedChanged,
            this, [this](double) { synchronize(false); });
    connect(m_runtimeData, &RuntimeData::fileDataChanged, this, [this] {
        reconcileResources();
        synchronize(false);
    });
    connect(m_runtimeData, &RuntimeData::fileReplaced, this, [this] {
        stop();
        clearProbes();
        m_resourceDurations.clear();
        m_resourcePaths.clear();
        m_missingResources.clear();
    });
}

TimelineAudioPlayer::~TimelineAudioPlayer()
{
    disconnect();
    clearVoices();
    clearProbes();
}

qint64 TimelineAudioPlayer::resourceDuration(const QString& resourceId) const
{
    return m_resourceDurations.value(resourceId, 0);
}

void TimelineAudioPlayer::requestResourceDuration(const QString& resourceId)
{
    if (m_resourceDurations.value(resourceId, 0) > 0) {
        emit resourceDurationChanged(resourceId, m_resourceDurations.value(resourceId));
        return;
    }
    const ResourceData* found = nullptr;
    for (const ResourceData& resource : m_runtimeData->fileData().resources) {
        if (resource.id == resourceId && resource.type == ResourceType::Audio) {
            found = &resource;
            break;
        }
    }
    if (!found) {
        emit resourceProbeFailed(resourceId, QStringLiteral("音频资源不存在"));
        return;
    }
    const QString path = ResourceFiles::resolveResourcePath(
        m_runtimeData->currentFilePath(), found->relativePath);
    for (Probe* probe : m_probes) {
        if (probe->resourceId == resourceId)
            return;
    }
    startProbe(resourceId, resourceId, path);
}

void TimelineAudioPlayer::probeFile(const QString& token, const QString& absolutePath)
{
    if (token.isEmpty() || m_probes.contains(token))
        return;
    startProbe(token, QString(), absolutePath);
}

void TimelineAudioPlayer::stop()
{
    clearVoices();
}

void TimelineAudioPlayer::synchronize(bool forcePosition)
{
    const double t = m_timelinePlayer->currentTime();
    QList<QPair<AudioClipData, QString>> known;
    QSet<QString> knownIds;
    QSet<QString> activeIds;
    bool availabilityChanged = false;
    for (const AudioTrackData& track : m_runtimeData->fileData().timeline.audioTracks) {
        for (const AudioClipData& clip : track.clips) {
            const ResourceData* resource = nullptr;
            for (const ResourceData& candidate : m_runtimeData->fileData().resources) {
                if (candidate.id == clip.resourceId
                    && candidate.type == ResourceType::Audio) {
                    resource = &candidate;
                    break;
                }
            }
            if (!resource)
                continue;
            const QString path = ResourceFiles::resolveResourcePath(
                m_runtimeData->currentFilePath(), resource->relativePath);
            const bool missing = path.isEmpty() || !QFileInfo::exists(path);
            if (missing) {
                if (!m_missingResources.contains(resource->id)) {
                    m_missingResources.insert(resource->id);
                    availabilityChanged = true;
                }
                continue;
            }
            if (m_missingResources.remove(resource->id))
                availabilityChanged = true;
            known.append(qMakePair(clip, path));
            knownIds.insert(clip.id);
            if (t >= clip.start && t < clip.end())
                activeIds.insert(clip.id);
        }
    }

    const QList<QString> oldIds = m_voices.keys();
    for (const QString& clipId : oldIds) {
        if (!knownIds.contains(clipId))
            removeVoice(clipId);
    }

    for (const auto& entry : known) {
        const AudioClipData& clip = entry.first;
        const QString& path = entry.second;
        bool voiceForcePosition = forcePosition;
        Voice* voice = m_voices.value(clip.id, nullptr);
        if (voice && (voice->clip != clip || voice->absolutePath != path)) {
            removeVoice(clip.id);
            voice = nullptr;
            voiceForcePosition = true;
        }
        if (!voice) {
            voice = new Voice;
            voice->clip = clip;
            voice->absolutePath = path;
            voice->output = new QAudioOutput(this);
            voice->output->setVolume(1.0);
            voice->player = new QMediaPlayer(this);
            voice->player->setAudioOutput(voice->output);
            voice->player->setPlaybackRate(m_timelinePlayer->playbackSpeed());
            m_voices.insert(clip.id, voice);
            QMediaPlayer* player = voice->player;
            const QString clipId = clip.id;
            const QString resourceId = clip.resourceId;
            connect(player, &QMediaPlayer::mediaStatusChanged, this,
                    [this, player, clipId](QMediaPlayer::MediaStatus status) {
                        Voice* current = m_voices.value(clipId, nullptr);
                        if (!current || current->player != player)
                            return;
                        if (status == QMediaPlayer::LoadedMedia
                            || status == QMediaPlayer::BufferedMedia) {
                            synchronize(false);
                        }
                    });
            connect(player, &QMediaPlayer::durationChanged, this,
                    [this, player, clipId, resourceId](qint64 duration) {
                        Voice* current = m_voices.value(clipId, nullptr);
                        if (!current || current->player != player || duration <= 0)
                            return;
                        m_resourceDurations.insert(resourceId, duration);
                        emit resourceDurationChanged(resourceId, duration);
                    });
            player->setSource(QUrl::fromLocalFile(path));
            voiceForcePosition = true;
        }

        QMediaPlayer* player = voice->player;
        player->setPlaybackRate(m_timelinePlayer->playbackSpeed());
        if (!activeIds.contains(clip.id)) {
            if (player->playbackState() != QMediaPlayer::StoppedState)
                player->stop();
            continue;
        }

        const qint64 expected = static_cast<qint64>(
            (clip.sourceStart + (t - clip.start)) * 1000.0);
        const bool loaded = player->mediaStatus() == QMediaPlayer::LoadedMedia
            || player->mediaStatus() == QMediaPlayer::BufferedMedia;
        if (m_timelinePlayer->isPlaying()) {
            if (loaded) {
                if (voiceForcePosition || player->playbackState() != QMediaPlayer::PlayingState
                    || qAbs(player->position() - expected) > 250) {
                    player->setPosition(expected);
                }
                if (player->playbackState() != QMediaPlayer::PlayingState)
                    player->play();
            }
        } else {
            if (player->playbackState() == QMediaPlayer::PlayingState)
                player->pause();
            if (loaded && voiceForcePosition)
                player->setPosition(expected);
        }
    }
    if (availabilityChanged)
        emit resourceAvailabilityChanged();
}

void TimelineAudioPlayer::removeVoice(const QString& clipId)
{
    Voice* voice = m_voices.take(clipId);
    if (!voice)
        return;
    voice->player->disconnect(this);
    voice->player->stop();
    delete voice->player;
    delete voice->output;
    delete voice;
}

void TimelineAudioPlayer::clearVoices()
{
    const QList<QString> ids = m_voices.keys();
    for (const QString& id : ids)
        removeVoice(id);
}

void TimelineAudioPlayer::startProbe(const QString& token, const QString& resourceId,
                                     const QString& absolutePath)
{
    auto* probe = new Probe;
    probe->token = token;
    probe->resourceId = resourceId;
    probe->absolutePath = absolutePath;
    m_probes.insert(token, probe);
    if (absolutePath.isEmpty() || !QFileInfo::exists(absolutePath)) {
        finishProbe(token, QStringLiteral("音频文件缺失"));
        return;
    }

    probe->player = new QMediaPlayer(this);
    QMediaPlayer* player = probe->player;
    connect(player, &QMediaPlayer::durationChanged, this,
            [this, player, token](qint64 duration) {
                Probe* current = m_probes.value(token, nullptr);
                if (!current || current->player != player)
                    return;
                current->durationMs = duration;
                if (duration > 0
                    && (player->mediaStatus() == QMediaPlayer::LoadedMedia
                        || player->mediaStatus() == QMediaPlayer::BufferedMedia)) {
                    finishProbe(token);
                }
            });
    connect(player, &QMediaPlayer::mediaStatusChanged, this,
            [this, player, token](QMediaPlayer::MediaStatus status) {
                Probe* current = m_probes.value(token, nullptr);
                if (!current || current->player != player)
                    return;
                if ((status == QMediaPlayer::LoadedMedia
                     || status == QMediaPlayer::BufferedMedia)
                    && current->durationMs > 0) {
                    finishProbe(token);
                } else if (status == QMediaPlayer::InvalidMedia) {
                    finishProbe(token, player->errorString().isEmpty()
                                           ? QStringLiteral("无法解码音频")
                                           : player->errorString());
                }
            });
    connect(player, &QMediaPlayer::errorOccurred, this,
            [this, player, token](QMediaPlayer::Error, const QString& error) {
                Probe* current = m_probes.value(token, nullptr);
                if (current && current->player == player)
                    finishProbe(token, error.isEmpty() ? QStringLiteral("音频加载失败") : error);
            });
    player->setSource(QUrl::fromLocalFile(absolutePath));
}

void TimelineAudioPlayer::finishProbe(const QString& token, const QString& error)
{
    Probe* probe = m_probes.take(token);
    if (!probe)
        return;
    const QString resourceId = probe->resourceId;
    const qint64 duration = probe->durationMs;
    const QString path = probe->absolutePath;
    if (probe->player) {
        probe->player->disconnect(this);
        probe->player->stop();
        delete probe->player;
    }
    delete probe;

    const QString finalError = error.isEmpty() && duration <= 0
        ? QStringLiteral("音频时长无效") : error;
    if (finalError.isEmpty() && !resourceId.isEmpty()) {
        m_resourceDurations.insert(resourceId, duration);
        m_resourcePaths.insert(resourceId, path);
        emit resourceDurationChanged(resourceId, duration);
    } else if (!resourceId.isEmpty()) {
        emit resourceProbeFailed(resourceId, finalError);
    }
    emit probeFinished(token, finalError.isEmpty() ? duration : 0, finalError);
}

void TimelineAudioPlayer::clearProbes()
{
    const QList<Probe*> probes = m_probes.values();
    m_probes.clear();
    for (Probe* probe : probes) {
        if (probe->player) {
            probe->player->disconnect(this);
            probe->player->stop();
            delete probe->player;
        }
        delete probe;
    }
}

void TimelineAudioPlayer::reconcileResources()
{
    QHash<QString, QString> paths;
    for (const ResourceData& resource : m_runtimeData->fileData().resources) {
        if (resource.type == ResourceType::Audio) {
            paths.insert(resource.id, ResourceFiles::resolveResourcePath(
                m_runtimeData->currentFilePath(), resource.relativePath));
        }
    }
    const QList<QString> cachedIds = m_resourceDurations.keys();
    for (const QString& id : cachedIds) {
        if (!paths.contains(id) || m_resourcePaths.value(id) != paths.value(id))
            m_resourceDurations.remove(id);
    }

    const QList<QString> tokens = m_probes.keys();
    for (const QString& token : tokens) {
        Probe* probe = m_probes.value(token, nullptr);
        if (!probe || probe->resourceId.isEmpty())
            continue;
        if (!paths.contains(probe->resourceId))
            finishProbe(token, QStringLiteral("音频资源已移除"));
        else if (probe->absolutePath != paths.value(probe->resourceId))
            finishProbe(token, QStringLiteral("音频资源路径已变化"));
    }
    m_resourcePaths = paths;
}
