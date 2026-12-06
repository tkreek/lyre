#pragma once

#include <QAudioBufferOutput>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QTimer>
#include <vector>

class QAudioBuffer;
class QMediaPlayer;

// The playing audio's frequency spectrum, for the full-screen view's line.
// The player hands over a copy of every buffer as it plays; while something
// is drawing the spectrum (`active`), each frame analyses the most recent
// stretch of it into bands from deep bass on the left to treble on the
// right, eased so the line moves like a meter rather than flickering.
// Nothing is analysed while it's inactive or the music is paused, and the
// frame timer stops once the line has settled.
class Spectrum : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    // One level per band, 0 to 1.
    Q_PROPERTY(QList<qreal> levels READ levels NOTIFY levelsChanged)
    // Each band's recent high point, falling back slowly, for a fainter
    // trace above the line.
    Q_PROPERTY(QList<qreal> peaks READ peaks NOTIFY levelsChanged)

public:
    static constexpr int bands = 64;
    static constexpr int windowSize = 4096;
    static constexpr int sampleRate = 48000;

    explicit Spectrum(QMediaPlayer *media, QObject *parent = nullptr);

    bool active() const { return m_active; }
    void setActive(bool active);
    QList<qreal> levels() const { return m_levels; }
    QList<qreal> peaks() const { return m_peaks; }

    // The band levels of `count` mono samples (a power of two): bands are
    // spaced evenly in pitch from 40 Hz to 16 kHz, and loudness is mapped
    // from decibels onto 0 to 1.
    static QList<qreal> analyze(const float *samples, int count, int rate, int bandCount);

signals:
    void activeChanged();
    void levelsChanged();

private:
    void receive(const QAudioBuffer &buffer);
    void frame();

    QAudioBufferOutput m_output;
    QTimer m_timer;
    QElapsedTimer m_sinceAudio;
    // The last windowSize samples, oldest first from m_write.
    std::vector<float> m_ring;
    int m_write = 0;
    bool m_active = false;
    QList<qreal> m_levels;
    QList<qreal> m_peaks;
};
