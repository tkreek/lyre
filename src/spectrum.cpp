#include "spectrum.h"

#include <QAudioBuffer>
#include <QAudioFormat>
#include <QMediaPlayer>
#include <algorithm>
#include <cmath>
#include <complex>

namespace {
constexpr double pi = 3.14159265358979323846;
constexpr int frameMs = 16;
// Audio stops arriving when playback pauses; after this long the line
// sinks to rest.
constexpr qint64 silenceAfterMs = 120;
constexpr double lowestHz = 40;
constexpr double highestHz = 16000;
// The loudness range drawn, after the treble tilt below.
constexpr double floorDb = -58;
constexpr double ceilingDb = -16;

QAudioFormat monoFloat() {
    QAudioFormat format;
    format.setSampleFormat(QAudioFormat::Float);
    format.setChannelCount(1);
    format.setSampleRate(Spectrum::sampleRate);
    return format;
}

// In-place iterative radix-2 FFT.
void fft(std::vector<std::complex<float>> &a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double angle = -2 * pi / double(len);
        const std::complex<float> step(float(std::cos(angle)), float(std::sin(angle)));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1);
            for (size_t k = 0; k < len / 2; ++k) {
                const auto u = a[i + k];
                const auto v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= step;
            }
        }
    }
}
}

Spectrum::Spectrum(QMediaPlayer *media, QObject *parent)
    : QObject(parent), m_output(monoFloat()), m_ring(windowSize, 0.0f), m_levels(bands, 0.0), m_peaks(bands, 0.0) {
    // Attached for good rather than only while active: swapping a player's
    // outputs mid-track can interrupt the sound, and the copy costs little.
    media->setAudioBufferOutput(&m_output);
    connect(&m_output, &QAudioBufferOutput::audioBufferReceived, this, &Spectrum::receive);
    m_timer.setInterval(frameMs);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Spectrum::frame);
}

void Spectrum::setActive(bool active) {
    if (active == m_active)
        return;
    m_active = active;
    if (!active) {
        m_timer.stop();
        m_levels.fill(0.0);
        m_peaks.fill(0.0);
        emit levelsChanged();
    }
    emit activeChanged();
}

void Spectrum::receive(const QAudioBuffer &buffer) {
    m_sinceAudio.start();
    if (!m_active)
        return;
    const float *data = buffer.constData<float>();
    const int count = int(buffer.frameCount()) * buffer.format().channelCount();
    if (!data || buffer.format().sampleFormat() != QAudioFormat::Float)
        return;
    const int channels = std::max(1, buffer.format().channelCount());
    for (int i = 0; i < count; i += channels) {
        m_ring[m_write] = data[i];
        m_write = (m_write + 1) % windowSize;
    }
    if (!m_timer.isActive())
        m_timer.start();
}

void Spectrum::frame() {
    const bool playing = m_sinceAudio.isValid() && m_sinceAudio.elapsed() < silenceAfterMs;
    QList<qreal> target(bands, 0.0);
    if (playing) {
        std::vector<float> window(windowSize);
        std::rotate_copy(m_ring.begin(), m_ring.begin() + m_write, m_ring.end(), window.begin());
        target = analyze(window.data(), windowSize, sampleRate, bands);
    }

    // Rise quickly, fall gently, and let the peaks drift down slower still.
    bool resting = !playing;
    for (int i = 0; i < bands; ++i) {
        qreal &level = m_levels[i];
        level += (target[i] - level) * (target[i] > level ? 0.6 : 0.14);
        qreal &peak = m_peaks[i];
        peak = std::max(level, peak - 0.004);
        if (level > 0.002 || peak > 0.002)
            resting = false;
    }
    if (resting) {
        m_levels.fill(0.0);
        m_peaks.fill(0.0);
        m_timer.stop();
    }
    emit levelsChanged();
}

QList<qreal> Spectrum::analyze(const float *samples, int count, int rate, int bandCount) {
    if (bandCount <= 0 || count < 2 || (count & (count - 1)))
        return {};
    std::vector<std::complex<float>> bins(count);
    // Hann window, so a loud bass note doesn't smear across the treble.
    for (int i = 0; i < count; ++i) {
        const double hann = 0.5 - 0.5 * std::cos(2 * pi * i / (count - 1));
        bins[i] = std::complex<float>(float(samples[i] * hann), 0.0f);
    }
    fft(bins);

    // A full-scale sine reads 1 after the window's halving.
    const int half = count / 2;
    std::vector<double> amplitude(half);
    for (int k = 0; k < half; ++k)
        amplitude[k] = std::abs(bins[k]) * 4.0 / count;
    const double binHz = double(rate) / count;
    auto at = [&](double hz) {
        // Linear between the two nearest bins, for bass bands narrower
        // than a bin.
        const double k = std::clamp(hz / binHz, 0.0, double(half - 1));
        const int lo = int(k);
        const int hi = std::min(lo + 1, half - 1);
        return amplitude[lo] + (amplitude[hi] - amplitude[lo]) * (k - lo);
    };

    QList<qreal> levels(bandCount, 0.0);
    const double ratio = std::pow(highestHz / lowestHz, 1.0 / bandCount);
    for (int b = 0; b < bandCount; ++b) {
        const double from = lowestHz * std::pow(ratio, b);
        const double to = from * ratio;
        const double centre = std::sqrt(from * to);
        double value = at(centre);
        for (int k = int(std::ceil(from / binHz)); k <= int(to / binHz) && k < half; ++k)
            value = std::max(value, amplitude[k]);
        // Music carries far less energy in the treble; tilting up 3 dB an
        // octave keeps the right side of the line from lying flat.
        const double db = 20 * std::log10(value + 1e-9) + 3 * std::log2(centre / 1000);
        levels[b] = std::clamp((db - floorDb) / (ceilingDb - floorDb), 0.0, 1.0);
    }
    // Smoothed across neighbours, so the line rolls in hills rather than
    // standing in spikes.
    static constexpr double kernel[] = {1, 2, 3, 2, 1};
    QList<qreal> smooth(bandCount, 0.0);
    for (int b = 0; b < bandCount; ++b) {
        double sum = 0, weight = 0;
        for (int k = -2; k <= 2; ++k) {
            if (b + k < 0 || b + k >= bandCount)
                continue;
            sum += kernel[k + 2] * levels[b + k];
            weight += kernel[k + 2];
        }
        smooth[b] = sum / weight;
    }
    return smooth;
}
