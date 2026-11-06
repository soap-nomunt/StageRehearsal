#pragma once

#include "data/DataTypes.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>

class QAudioOutput;
class QMediaPlayer;
class RuntimeData;
class TimelinePlayer;

class TimelineAudioPlayer : public QObject {
    Q_OBJECT
public:
    TimelineAudioPlayer(RuntimeData* runtimeData, TimelinePlayer* timelinePlayer,
                        QObject* parent = nullptr);
    ~TimelineAudioPlayer() override;

    qint64 resourceDuration(const QString& resourceId) const;
    void requestResourceDuration(const QString& resourceId);
    void probeFile(const QString& token, const QString& absolutePath);
    void stop();

signals:
    void probeFinished(const QString& token, qint64 durationMs, const QString& error);
    void resourceDurationChanged(const QString& resourceId, qint64 durationMs);
    void resourceProbeFailed(const QString& resourceId, const QString& error);
    void resourceAvailabilityChanged();

private:
    struct Voice {
        AudioClipData clip;
        QString absolutePath;
        QMediaPlayer* player = nullptr;
        QAudioOutput* output = nullptr;
    };

    struct Probe {
        QString token;
        QString resourceId;
        QString absolutePath;
        qint64 durationMs = 0;
        QMediaPlayer* player = nullptr;
    };

    void synchronize(bool forcePosition);
    void removeVoice(const QString& clipId);
    void clearVoices();
    void startProbe(const QString& token, const QString& resourceId,
                    const QString& absolutePath);
    void finishProbe(const QString& token, const QString& error = QString());
    void clearProbes();
    void reconcileResources();

    RuntimeData* m_runtimeData = nullptr;
    TimelinePlayer* m_timelinePlayer = nullptr;
    QHash<QString, Voice*> m_voices;
    QHash<QString, Probe*> m_probes;
    QHash<QString, qint64> m_resourceDurations;
    QHash<QString, QString> m_resourcePaths;
    QSet<QString> m_missingResources;
};
