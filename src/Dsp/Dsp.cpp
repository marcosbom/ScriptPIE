#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <mutex>
#include <new>
#include <string>
#include <string_view>
#include <vector>

#if defined(_WIN32)
#define SPX_EXPORT extern "C" __declspec(dllexport)
#else
#define SPX_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace {
constexpr double OmittedSentinel = -1e308;
constexpr uint64_t MaxFilterInstances = 16384;
constexpr uint64_t MaxFilterWindow = 4096;
constexpr uint64_t MaxFilterSamples = 65536;
constexpr uint64_t MaxFusionInstances = 4096;
constexpr double MaxDeltaMs = 1000.0;
constexpr double MaxStepMs = 10.0;
constexpr double Pi = 3.141592653589793238462643383279502884;

using PulseFn = int32_t(*)(void*);
thread_local int32_t tlsErrorCode = 0;
thread_local std::string tlsErrorMessage;
thread_local PulseFn tlsPulse = nullptr;
thread_local void* tlsPulseContext = nullptr;

struct Failure { int32_t code; std::string message; };
inline void clearError() noexcept { tlsErrorCode = 0; tlsErrorMessage.clear(); }
inline void pulse() {
    if (!tlsPulse) return;
    const int32_t code = tlsPulse(tlsPulseContext);
    if (code != 0) throw Failure{code, code == 1001 ? "Limite de instrucoes/tempo do ciclo excedido." : "Execucao interrompida."};
}
template<class R, class F> R guard(R fallback, F&& op) noexcept {
    clearError();
    try { return op(); }
    catch (const Failure& e) { tlsErrorCode = e.code; tlsErrorMessage = e.message; return fallback; }
    catch (const std::bad_alloc&) { tlsErrorCode = 1003; tlsErrorMessage = "Memoria DSP insuficiente."; return fallback; }
    catch (...) { tlsErrorCode = 5; tlsErrorMessage = "Falha interna no DSP."; return fallback; }
}
template<class F> void guardVoid(F&& op) noexcept {
    clearError();
    try { op(); }
    catch (const Failure& e) { tlsErrorCode = e.code; tlsErrorMessage = e.message; }
    catch (const std::bad_alloc&) { tlsErrorCode = 1003; tlsErrorMessage = "Memoria DSP insuficiente."; }
    catch (...) { tlsErrorCode = 5; tlsErrorMessage = "Falha interna no DSP."; }
}

std::mutex gQuotaMutex;
uint64_t gFilterInstances = 0;
uint64_t gFilterSamples = 0;
uint64_t gFusionInstances = 0;

struct FilterHistory { double previous = 0, result = 0; long double sum = 0; std::deque<double> samples; };
double checked(long double value) {
    if (!std::isfinite(value) || std::abs(value) > std::numeric_limits<double>::max())
        throw Failure{6, "Resultado do filtro fora dos limites de Double."};
    return static_cast<double>(value);
}
double angle(double value) {
    double result = std::fmod(value, 2 * Pi);
    if (result >= Pi) result -= 2 * Pi;
    else if (result < -Pi) result += 2 * Pi;
    return result == 0 ? 0 : result;
}
constexpr std::array<std::string_view, 9> kModes{
    "delta", "smooth", "smoothangle", "movingaverage", "median",
    "ratelimit", "rejectspike", "derivative", "integrate"
};
bool windowed(std::string_view mode) { return mode == "movingaverage" || mode == "median"; }
bool timed(std::string_view mode) { return mode == "derivative" || mode == "integrate"; }

FilterHistory advance(const FilterHistory* previous, std::string_view mode, double x, double parameter, size_t window) {
    FilterHistory next;
    next.previous = x;
    next.result = x;
    if (window) {
        if (previous) { next.samples = previous->samples; next.sum = previous->sum; }
        if (next.samples.size() == window) { next.sum -= next.samples.front(); next.samples.pop_front(); }
        next.samples.push_back(x);
        next.sum += x;
        if (mode == "movingaverage") next.result = checked(next.sum / next.samples.size());
        else {
            std::vector<double> sorted;
            size_t work = 0;
            sorted.reserve(next.samples.size());
            for (double value : next.samples) { sorted.push_back(value); if ((++work & 127) == 0) pulse(); }
            std::sort(sorted.begin(), sorted.end(), [&](double a, double b) { if ((++work & 127) == 0) pulse(); return a < b; });
            const size_t middle = sorted.size() / 2;
            next.result = sorted.size() % 2 ? sorted[middle] : checked((static_cast<long double>(sorted[middle - 1]) + sorted[middle]) / 2);
        }
    } else if (!previous) {
        next.result = mode == "delta" || timed(mode) ? 0 : mode == "smoothangle" ? angle(x) : x;
    } else {
        const long double input = x, last = previous->previous, output = previous->result;
        if (mode == "delta") next.result = checked(input - last);
        else if (mode == "smooth") next.result = checked(parameter == 0 ? output : parameter == 1 ? input : output + parameter * (input - output));
        else if (mode == "smoothangle") next.result = angle(checked(output + parameter * angle(angle(x) - angle(previous->result))));
        else if (mode == "ratelimit") next.result = checked(output + std::clamp(input - output, -static_cast<long double>(parameter), static_cast<long double>(parameter)));
        else if (mode == "rejectspike") next.result = std::abs(input - output) > parameter ? previous->result : x;
        else if (mode == "derivative") next.result = parameter == 0 ? 0 : checked((input - last) * 1000 / parameter);
        else if (mode == "integrate") next.result = checked(output + (last + input) * 0.5L * (static_cast<long double>(parameter) / 1000));
    }
    pulse();
    return next;
}
void commit(FilterHistory& target, FilterHistory& next) noexcept {
    target.previous = next.previous;
    target.result = next.result;
    target.sum = next.sum;
    target.samples.swap(next.samples);
}

class Filter {
    FilterHistory history_;
    int64_t mode_ = 1, window_ = 8, count_ = 0;
    double factor_ = 0.20, threshold_ = 0, maxStep_ = 0;
public:
    Filter() {
        std::lock_guard lock(gQuotaMutex);
        if (gFilterInstances >= MaxFilterInstances) throw Failure{1003, "Limite de instancias Filter excedido."};
        ++gFilterInstances;
    }
    ~Filter() {
        reset();
        std::lock_guard lock(gQuotaMutex);
        if (gFilterInstances > 0) --gFilterInstances;
    }
    void reset() noexcept {
        {
            std::lock_guard lock(gQuotaMutex);
            const auto n = history_.samples.size();
            gFilterSamples = gFilterSamples >= n ? gFilterSamples - n : 0;
        }
        history_.samples.clear();
        history_.previous = 0;
        history_.result = 0;
        history_.sum = 0;
        count_ = 0;
    }
    int64_t mode() const noexcept { return mode_; }
    int64_t window() const noexcept { return window_; }
    double factor() const noexcept { return factor_; }
    double threshold() const noexcept { return threshold_; }
    double maxStep() const noexcept { return maxStep_; }
    double value() const noexcept { return history_.result; }
    double lastInput() const noexcept { return history_.previous; }
    int64_t count() const noexcept { return count_; }
    bool ready() const noexcept { return count_ != 0; }

    void setMode(int64_t v) {
        if (v < 0 || uint64_t(v) >= kModes.size()) throw Failure{5, "Filter.Mode requer um membro de FilterMode."};
        if (v != mode_) { reset(); mode_ = v; }
    }
    void setWindow(int64_t v) {
        if (v < 1 || uint64_t(v) > MaxFilterWindow) throw Failure{5, "Filter.Window deve ter de 1 a 4096 amostras."};
        if (v != window_ && windowed(kModes[size_t(mode_)])) reset();
        window_ = v;
    }
    void setFactor(double v) {
        if (!std::isfinite(v) || v < 0 || v > 1) throw Failure{5, "Filter.Factor deve estar entre 0 e 1."};
        factor_ = v;
    }
    void setThreshold(double v) {
        if (!std::isfinite(v) || v < 0) throw Failure{5, "Filter.Threshold deve ser finito e nao negativo."};
        threshold_ = v;
    }
    void setMaxStep(double v) {
        if (!std::isfinite(v) || v < 0) throw Failure{5, "Filter.MaxStep deve ser finito e nao negativo."};
        maxStep_ = v;
    }
    double update(double x, double rawDt) {
        const auto mode = kModes[size_t(mode_)];
        const bool hasDt = rawDt != OmittedSentinel;
        const double dt = hasDt ? rawDt : 0.0;
        if (!std::isfinite(x) || !std::isfinite(dt)) throw Failure{5, "Filter requer um numero finito."};
        if (dt < 0 || (!hasDt && timed(mode))) throw Failure{5, "Informe DeltaMs nao negativo em Filter.Update para Derivative/Integrate."};
        if (count_ == INT64_MAX) throw Failure{1003, "Contador de Filter excedido."};
        const auto window = windowed(mode) ? size_t(window_) : 0;
        const auto old = history_.samples.size();
        if (window) {
            std::lock_guard lock(gQuotaMutex);
            if (std::min(window, old + 1) > MaxFilterSamples - (gFilterSamples - old))
                throw Failure{1003, "Limite de amostras de objetos Filter excedido."};
        }
        const auto parameter = timed(mode) ? dt : mode == "rejectspike" ? threshold_ : mode == "ratelimit" ? maxStep_ : factor_;
        pulse();
        auto next = advance(count_ ? &history_ : nullptr, mode, x, parameter, window);
        {
            std::lock_guard lock(gQuotaMutex);
            const auto newSize = next.samples.size();
            if (window && newSize > old && newSize - old > MaxFilterSamples - gFilterSamples)
                throw Failure{1003, "Limite de amostras de objetos Filter excedido."};
            gFilterSamples = gFilterSamples - old + newSize;
        }
        commit(history_, next);
        ++count_;
        return history_.result;
    }
};

using Vec = std::array<double, 3>;
using Quat = std::array<double, 4>;

template<size_t N> bool normalize(std::array<double, N>& v) {
    double scale = 0;
    for (double x : v) {
        if (!std::isfinite(x)) throw Failure{6, "Resultado de fusao fora de Double."};
        scale = std::max(scale, std::abs(x));
    }
    if (scale == 0) return false;
    double sum = 0;
    for (auto& x : v) { x /= scale; sum += x * x; }
    const double n = std::sqrt(sum);
    for (auto& x : v) x /= n;
    return true;
}

struct Rotation {
    Vec x, y, z;
    explicit Rotation(const Quat& q) {
        const auto [w, a, b, c] = q;
        x = {1 - 2 * (b * b + c * c), 2 * (a * b - w * c), 2 * (a * c + w * b)};
        y = {2 * (a * b + w * c), 1 - 2 * (a * a + c * c), 2 * (b * c - w * a)};
        z = {2 * (a * c - w * b), 2 * (b * c + w * a), 1 - 2 * (a * a + b * b)};
    }
    Vec toBody(double hx, double hz) const {
        return {hx * x[0] + hz * z[0], hx * x[1] + hz * z[1], hx * x[2] + hz * z[2]};
    }
};
double dot(const Vec& a, const Vec& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
Vec cross(const Vec& a, const Vec& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
Quat gyroRate(const Quat& q, const Vec& gyro) {
    const auto [w, x, y, z] = q;
    const auto [gx, gy, gz] = gyro;
    return {(-x * gx - y * gy - z * gz) * 0.5, (w * gx + y * gz - z * gy) * 0.5,
            (w * gy - x * gz + z * gx) * 0.5, (w * gz + x * gy - y * gx) * 0.5};
}
void gradient(Quat& sum, const Quat& q, const Rotation& r, const Vec& measured, double hx, double hz) {
    const auto [w, x, y, z] = q;
    const auto expected = r.toBody(hx, hz);
    const double a = expected[0] - measured[0], b = expected[1] - measured[1], c = expected[2] - measured[2];
    sum[0] += (-hz * y) * a + (-hx * z + hz * x) * b + (hx * y) * c;
    sum[1] += (hz * z) * a + (hx * y + hz * w) * b + (hx * z - 2 * hz * x) * c;
    sum[2] += (-2 * hx * y - hz * w) * a + (hx * x + hz * z) * b + (hx * w - 2 * hz * y) * c;
    sum[3] += (-2 * hx * z + hz * x) * a + (-hx * w + hz * y) * b + (hx * x) * c;
}

class Fusion {
    bool mahony_;
    Quat q_{1, 0, 0, 0};
    Vec integral_{};
    double kp_ = 0.5, ki_ = 0, beta_ = 0.2;
    int64_t count_ = 0;
public:
    explicit Fusion(bool mahony) : mahony_(mahony) {
        std::lock_guard lock(gQuotaMutex);
        if (gFusionInstances >= MaxFusionInstances) throw Failure{1003, "Limite de instancias de orientacao excedido."};
        ++gFusionInstances;
    }
    ~Fusion() {
        std::lock_guard lock(gQuotaMutex);
        if (gFusionInstances > 0) --gFusionInstances;
    }
    void reset() noexcept { q_ = {1, 0, 0, 0}; integral_ = {}; count_ = 0; }
    double kp() const { if (!mahony_) throw Failure{5, "Propriedade Kp indisponivel em Madgwick."}; return kp_; }
    double ki() const { if (!mahony_) throw Failure{5, "Propriedade Ki indisponivel em Madgwick."}; return ki_; }
    double beta() const { if (mahony_) throw Failure{5, "Propriedade Beta indisponivel em Mahony."}; return beta_; }
    void setKp(double v) { if (!mahony_) throw Failure{5, "Propriedade Kp indisponivel em Madgwick."}; if (!std::isfinite(v) || v < 0) throw Failure{5, "Ganho de orientacao deve ser finito e nao negativo."}; kp_ = v; }
    void setKi(double v) { if (!mahony_) throw Failure{5, "Propriedade Ki indisponivel em Madgwick."}; if (!std::isfinite(v) || v < 0) throw Failure{5, "Ganho de orientacao deve ser finito e nao negativo."}; ki_ = v; if (ki_ == 0) integral_ = {}; }
    void setBeta(double v) { if (mahony_) throw Failure{5, "Propriedade Beta indisponivel em Mahony."}; if (!std::isfinite(v) || v < 0) throw Failure{5, "Ganho de orientacao deve ser finito e nao negativo."}; beta_ = v; }
    double w() const noexcept { return q_[0]; }
    double x() const noexcept { return q_[1]; }
    double y() const noexcept { return q_[2]; }
    double z() const noexcept { return q_[3]; }
    double roll() const noexcept { const auto [w, x, y, z] = q_; return std::atan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y)); }
    double pitch() const noexcept { const auto [w, x, y, z] = q_; return std::asin(std::clamp(2 * (w * y - z * x), -1.0, 1.0)); }
    double yaw() const noexcept { const auto [w, x, y, z] = q_; return std::atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z)); }
    int64_t count() const noexcept { return count_; }
    bool ready() const noexcept { return count_ != 0; }

    void update(Vec gyro, Vec accel, Vec mag, double deltaMs) {
        if (!std::isfinite(deltaMs) || deltaMs < 0 || deltaMs > MaxDeltaMs) throw Failure{5, "DeltaMs deve estar entre 0 e 1000."};
        for (const auto& v : {gyro, accel, mag}) for (double x : v)
            if (!std::isfinite(x)) throw Failure{5, "Amostra de orientacao deve ser finita."};
        if (deltaMs == 0) return;
        if (count_ == INT64_MAX) throw Failure{1003, "Contador do filtro de orientacao excedido."};
        const bool useAccel = normalize(accel), useMag = useAccel && normalize(mag);
        const auto steps = int(std::ceil(deltaMs / MaxStepMs));
        const double dt = deltaMs / steps / 1000.0;
        auto q = q_;
        auto integral = integral_;
        for (int step = 0; step < steps; ++step) {
            if (step % 8 == 0) pulse();
            const Rotation r(q);
            const double hx = useMag ? std::hypot(dot(r.x, mag), dot(r.y, mag)) : 0;
            const double hz = useMag ? dot(r.z, mag) : 0;
            const bool heading = useMag && hx > 1e-12;
            auto rate = gyroRate(q, gyro);
            if (mahony_) {
                auto corrected = gyro;
                if (useAccel) {
                    auto error = cross(accel, r.z);
                    if (heading) {
                        const auto merror = cross(mag, r.toBody(hx, hz));
                        for (size_t i = 0; i < 3; ++i) error[i] += merror[i];
                    }
                    for (size_t i = 0; i < 3; ++i) {
                        integral[i] += ki_ * error[i] * dt;
                        corrected[i] += kp_ * error[i];
                    }
                }
                for (size_t i = 0; i < 3; ++i) corrected[i] += integral[i];
                rate = gyroRate(q, corrected);
            } else if (useAccel && beta_ > 0) {
                Quat correction{};
                gradient(correction, q, r, accel, 0, 1);
                if (heading) gradient(correction, q, r, mag, hx, hz);
                if (normalize(correction)) for (size_t i = 0; i < 4; ++i) rate[i] -= beta_ * correction[i];
            }
            for (size_t i = 0; i < 4; ++i) q[i] += rate[i] * dt;
            if (!normalize(q)) throw Failure{6, "Quaternion de orientacao degenerado."};
        }
        pulse();
        q_ = q;
        integral_ = integral;
        ++count_;
    }
};

Filter& asFilter(int64_t h) {
    if (!h) throw Failure{91, "Instancia Filter nao inicializada."};
    return *reinterpret_cast<Filter*>(static_cast<uintptr_t>(h));
}
Fusion& asFusion(int64_t h) {
    if (!h) throw Failure{91, "Instancia de orientacao nao inicializada."};
    return *reinterpret_cast<Fusion*>(static_cast<uintptr_t>(h));
}
} // namespace

SPX_EXPORT int32_t spx_last_error(const char** message) noexcept {
    const int32_t code = tlsErrorCode;
    if (message) *message = code ? tlsErrorMessage.c_str() : nullptr;
    tlsErrorCode = 0;
    return code;
}
SPX_EXPORT void spx_set_pulse(PulseFn fn, void* context) noexcept {
    tlsPulse = fn;
    tlsPulseContext = context;
}

SPX_EXPORT int64_t dsp_filter_create() noexcept {
    return guard<int64_t>(0, [] { return static_cast<int64_t>(reinterpret_cast<uintptr_t>(new Filter())); });
}
SPX_EXPORT void dsp_filter_destroy(int64_t h) noexcept {
    clearError();
    delete reinterpret_cast<Filter*>(static_cast<uintptr_t>(h));
}
SPX_EXPORT void dsp_filter_reset(int64_t h) noexcept { guardVoid([&] { asFilter(h).reset(); }); }
SPX_EXPORT int64_t dsp_filter_get_mode(int64_t h) noexcept { return guard<int64_t>(0, [&] { return asFilter(h).mode(); }); }
SPX_EXPORT void dsp_filter_set_mode(int64_t h, int64_t v) noexcept { guardVoid([&] { asFilter(h).setMode(v); }); }
SPX_EXPORT int64_t dsp_filter_get_window(int64_t h) noexcept { return guard<int64_t>(0, [&] { return asFilter(h).window(); }); }
SPX_EXPORT void dsp_filter_set_window(int64_t h, int64_t v) noexcept { guardVoid([&] { asFilter(h).setWindow(v); }); }
SPX_EXPORT double dsp_filter_get_factor(int64_t h) noexcept { return guard<double>(0, [&] { return asFilter(h).factor(); }); }
SPX_EXPORT void dsp_filter_set_factor(int64_t h, double v) noexcept { guardVoid([&] { asFilter(h).setFactor(v); }); }
SPX_EXPORT double dsp_filter_get_threshold(int64_t h) noexcept { return guard<double>(0, [&] { return asFilter(h).threshold(); }); }
SPX_EXPORT void dsp_filter_set_threshold(int64_t h, double v) noexcept { guardVoid([&] { asFilter(h).setThreshold(v); }); }
SPX_EXPORT double dsp_filter_get_maxstep(int64_t h) noexcept { return guard<double>(0, [&] { return asFilter(h).maxStep(); }); }
SPX_EXPORT void dsp_filter_set_maxstep(int64_t h, double v) noexcept { guardVoid([&] { asFilter(h).setMaxStep(v); }); }
SPX_EXPORT double dsp_filter_get_value(int64_t h) noexcept { return guard<double>(0, [&] { return asFilter(h).value(); }); }
SPX_EXPORT double dsp_filter_get_lastinput(int64_t h) noexcept { return guard<double>(0, [&] { return asFilter(h).lastInput(); }); }
SPX_EXPORT int64_t dsp_filter_get_count(int64_t h) noexcept { return guard<int64_t>(0, [&] { return asFilter(h).count(); }); }
SPX_EXPORT uint8_t dsp_filter_get_ready(int64_t h) noexcept { return guard<uint8_t>(0, [&] { return asFilter(h).ready() ? 1 : 0; }); }
SPX_EXPORT double dsp_filter_update(int64_t h, double sample, double deltaMs) noexcept {
    return guard<double>(0, [&] { return asFilter(h).update(sample, deltaMs); });
}

SPX_EXPORT int64_t dsp_mahony_create() noexcept {
    return guard<int64_t>(0, [] { return static_cast<int64_t>(reinterpret_cast<uintptr_t>(new Fusion(true))); });
}
SPX_EXPORT int64_t dsp_madgwick_create() noexcept {
    return guard<int64_t>(0, [] { return static_cast<int64_t>(reinterpret_cast<uintptr_t>(new Fusion(false))); });
}
SPX_EXPORT void dsp_fusion_destroy(int64_t h) noexcept {
    clearError();
    delete reinterpret_cast<Fusion*>(static_cast<uintptr_t>(h));
}
SPX_EXPORT void dsp_fusion_reset(int64_t h) noexcept { guardVoid([&] { asFusion(h).reset(); }); }
SPX_EXPORT double dsp_fusion_get_kp(int64_t h) noexcept { return guard<double>(0, [&] { return asFusion(h).kp(); }); }
SPX_EXPORT void dsp_fusion_set_kp(int64_t h, double v) noexcept { guardVoid([&] { asFusion(h).setKp(v); }); }
SPX_EXPORT double dsp_fusion_get_ki(int64_t h) noexcept { return guard<double>(0, [&] { return asFusion(h).ki(); }); }
SPX_EXPORT void dsp_fusion_set_ki(int64_t h, double v) noexcept { guardVoid([&] { asFusion(h).setKi(v); }); }
SPX_EXPORT double dsp_fusion_get_beta(int64_t h) noexcept { return guard<double>(0, [&] { return asFusion(h).beta(); }); }
SPX_EXPORT void dsp_fusion_set_beta(int64_t h, double v) noexcept { guardVoid([&] { asFusion(h).setBeta(v); }); }
SPX_EXPORT double dsp_fusion_get_w(int64_t h) noexcept { return guard<double>(0, [&] { return asFusion(h).w(); }); }
SPX_EXPORT double dsp_fusion_get_x(int64_t h) noexcept { return guard<double>(0, [&] { return asFusion(h).x(); }); }
SPX_EXPORT double dsp_fusion_get_y(int64_t h) noexcept { return guard<double>(0, [&] { return asFusion(h).y(); }); }
SPX_EXPORT double dsp_fusion_get_z(int64_t h) noexcept { return guard<double>(0, [&] { return asFusion(h).z(); }); }
SPX_EXPORT double dsp_fusion_get_roll(int64_t h) noexcept { return guard<double>(0, [&] { return asFusion(h).roll(); }); }
SPX_EXPORT double dsp_fusion_get_pitch(int64_t h) noexcept { return guard<double>(0, [&] { return asFusion(h).pitch(); }); }
SPX_EXPORT double dsp_fusion_get_yaw(int64_t h) noexcept { return guard<double>(0, [&] { return asFusion(h).yaw(); }); }
SPX_EXPORT int64_t dsp_fusion_get_count(int64_t h) noexcept { return guard<int64_t>(0, [&] { return asFusion(h).count(); }); }
SPX_EXPORT uint8_t dsp_fusion_get_ready(int64_t h) noexcept { return guard<uint8_t>(0, [&] { return asFusion(h).ready() ? 1 : 0; }); }
SPX_EXPORT void dsp_fusion_update(int64_t h, double gx, double gy, double gz, double ax, double ay, double az,
                                  double p7, double p8, double p9, double p10) noexcept {
    guardVoid([&] {
        const bool o8 = p8 == OmittedSentinel, o9 = p9 == OmittedSentinel, o10 = p10 == OmittedSentinel;
        if (o8 && o9 && o10) {
            asFusion(h).update({gx, gy, gz}, {ax, ay, az}, {0, 0, 0}, p7);
        } else if (!o8 && !o9 && !o10) {
            asFusion(h).update({gx, gy, gz}, {ax, ay, az}, {p7, p8, p9}, p10);
        } else {
            throw Failure{5, "Update requer 7 argumentos (IMU) ou 10 (MARG)."};
        }
    });
}
