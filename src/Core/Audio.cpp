#include "Audio.h"
#include "BinaryStorage.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>

namespace pie {
namespace {

constexpr double TwoPi = 6.28318530717958647692;
constexpr int DefaultBeepSampleRate = 44100;
constexpr size_t MaxWavFileBytes = 64 * 1024 * 1024;
constexpr size_t MaxPcmSamples = 48000 * 2 * 600; // up to 10 minutes stereo @ 48 kHz

uint16_t readU16Le(const uint8_t* p) noexcept {
    return uint16_t(uint16_t(p[0]) | (uint16_t(p[1]) << 8));
}

uint32_t readU32Le(const uint8_t* p) noexcept {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

int16_t floatToPcm16(double s) noexcept {
    const double clamped = std::clamp(s, -1.0, 1.0);
    const long v = std::lround(clamped * 32767.0);
    return int16_t(std::clamp<long>(v, -32768, 32767));
}

struct AudioClassBuilder {
    Program& p;
    std::string name;
    ClassInfo& cls;

    AudioClassBuilder(Program& program, const std::string& display)
        : p(program), name(lower(display)), cls(p.classes[name]) {
        cls.name = display;
    }

    struct ArgSpec {
        const char* name;
        const char* type;
        bool array = false;
        bool optional = false;
        Value defaultValue = int64_t(0);
    };

    std::string method(const std::string& member, const std::string& result,
                       std::initializer_list<ArgSpec> args = {}) {
        Routine r;
        r.name = name + "." + member;
        r.shortName = member;
        r.owner = name;
        r.function = !result.empty();
        r.memberPublic = true;
        r.audio = true;
        r.returnType = result;
        for (const auto& spec : args) {
            Parameter param;
            param.name = spec.name;
            param.type = spec.type;
            param.array = spec.array;
            param.byRef = spec.array;
            param.optional = spec.optional;
            if (spec.optional) {
                param.defaultExpression = std::make_shared<Expr>();
                param.defaultExpression->value = spec.defaultValue;
                param.defaultValue = spec.defaultValue;
            }
            r.parameters.push_back(std::move(param));
        }
        auto key = r.name;
        p.routines.emplace(key, std::move(r));
        return key;
    }

    void prop(const std::string& member, const std::string& type, bool writable = false) {
        auto get = method("@get:" + member, type);
        std::string let;
        if (writable) {
            let = method("@let:" + member, "", {{"value", type.c_str()}});
        }
        cls.properties.emplace(member, ClassProperty{type, get, let, {}, {}});
    }
};

void installAudioEnum(Program& p, const std::string& name,
                      std::initializer_list<std::pair<const char*, int64_t>> members) {
    const auto key = lower(name);
    if (p.enums.count(key)) return;
    EnumInfo info;
    info.visible = true;
    for (auto [member, value] : members) {
        const auto fullKey = key + "." + lower(member);
        auto node = std::make_shared<Expr>();
        node->value = value;
        p.constants.emplace(fullKey, ConstantInfo{"long", node, Value(value), {}, 2, key});
        info.members.push_back(fullKey);
    }
    p.enums.emplace(key, std::move(info));
}

double checkedFinite(const Value& v, const char* label, Location at) {
    const double n = number(v, at);
    if (!std::isfinite(n)) {
        throw Error(at, std::string(label) + " requer numero finito.", ErrorCode::InvalidArgument);
    }
    return n;
}

double checkedVolume(const Value& v, Location at) {
    return std::clamp(checkedFinite(v, "Volume", at), 0.0, 100.0);
}

double checkedPan(const Value& v, Location at) {
    return std::clamp(checkedFinite(v, "Pan", at), -100.0, 100.0);
}

double checkedSpeed(const Value& v, Location at) {
    const double s = checkedFinite(v, "Speed", at);
    if (s <= 0.0) {
        throw Error(at, "Speed deve ser maior que zero.", ErrorCode::InvalidArgument);
    }
    return std::clamp(s, 0.25, 4.0);
}

std::string resolveAudioPath(const Program& p, const std::string& utf8Path) {
    if (utf8Path.empty()) return {};
    try {
        std::filesystem::path raw = std::filesystem::u8path(utf8Path);
        if (raw.is_absolute()) return utf8Path;
        if (!p.filesLocalPath.empty()) {
            auto candidate = std::filesystem::u8path(p.filesLocalPath) / raw;
            std::error_code ec;
            if (std::filesystem::exists(candidate, ec) && !ec) {
                return candidate.u8string();
            }
        }
        {
            std::error_code ec;
            if (std::filesystem::exists(raw, ec) && !ec) {
                return raw.u8string();
            }
        }
        if (!p.filesAppPath.empty()) {
            auto candidate = std::filesystem::u8path(p.filesAppPath) / raw;
            std::error_code ec;
            if (std::filesystem::exists(candidate, ec) && !ec) {
                return candidate.u8string();
            }
        }
    } catch (...) {
    }
    return utf8Path;
}

void parseAppTarget(const Value& targetValue, StringCode code, Location at, std::string& outName, int64_t& outPid) {
    outName.clear();
    outPid = 0;
    if (const auto* s = std::get_if<StringValue>(&targetValue)) {
        outName = stringToUtf8(*s, code, at);
        if (outName.empty()) {
            throw Error(at, "Alvo de Audio por aplicativo nao pode ser vazio.", ErrorCode::InvalidArgument);
        }
        return;
    }
    if (const auto* i = std::get_if<int64_t>(&targetValue)) {
        if (*i <= 0) {
            throw Error(at, "PID de aplicativo deve ser positivo.", ErrorCode::InvalidArgument);
        }
        outPid = *i;
        return;
    }
    if (const auto* d = std::get_if<double>(&targetValue)) {
        if (!std::isfinite(*d) || *d <= 0.0 || std::trunc(*d) != *d || *d > double(std::numeric_limits<uint32_t>::max())) {
            throw Error(at, "PID de aplicativo invalido.", ErrorCode::InvalidArgument);
        }
        outPid = int64_t(*d);
        return;
    }
    throw Error(at, "Alvo de Audio por aplicativo requer String (nome) ou inteiro (PID).", ErrorCode::TypeMismatch);
}

} // namespace

bool decodeWavMemory(const uint8_t* bytes, size_t size, AudioPcmBuffer& out, std::string& error) {
    out = {};
    error.clear();
    if (!bytes || size < 44) {
        error = "Arquivo WAV muito pequeno ou invalido.";
        return false;
    }
    if (std::memcmp(bytes, "RIFF", 4) != 0 || std::memcmp(bytes + 8, "WAVE", 4) != 0) {
        error = "Cabecalho RIFF/WAVE ausente.";
        return false;
    }

    uint16_t formatTag = 0;
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    bool hasFmt = false;
    const uint8_t* dataPtr = nullptr;
    size_t dataSize = 0;

    size_t pos = 12;
    while (pos + 8 <= size) {
        const uint8_t* id = bytes + pos;
        const uint32_t chunkSize = readU32Le(bytes + pos + 4);
        pos += 8;
        if (chunkSize > size - pos) {
            if (std::memcmp(id, "data", 4) == 0 && size > pos) {
                // Tolerate slightly truncated trailing data chunk.
                dataPtr = bytes + pos;
                dataSize = size - pos;
                break;
            }
            error = "Bloco WAV truncado.";
            return false;
        }
        if (std::memcmp(id, "fmt ", 4) == 0) {
            if (chunkSize < 16) {
                error = "Bloco fmt WAV invalido.";
                return false;
            }
            formatTag = readU16Le(bytes + pos);
            channels = readU16Le(bytes + pos + 2);
            sampleRate = readU32Le(bytes + pos + 4);
            bitsPerSample = readU16Le(bytes + pos + 14);
            if (formatTag == 0xFFFE && chunkSize >= 40) {
                // WAVE_FORMAT_EXTENSIBLE: SubFormat GUID starts at offset 24; first 2 bytes are format tag.
                formatTag = readU16Le(bytes + pos + 24);
            }
            hasFmt = true;
        } else if (std::memcmp(id, "data", 4) == 0) {
            dataPtr = bytes + pos;
            dataSize = chunkSize;
        }
        pos += chunkSize + (chunkSize & 1u);
    }

    if (!hasFmt || !dataPtr || dataSize == 0) {
        error = "WAV sem blocos fmt ou data validos.";
        return false;
    }
    if (channels == 0 || channels > 8) {
        error = "Numero de canais WAV nao suportado.";
        return false;
    }
    if (sampleRate < 4000 || sampleRate > 192000) {
        error = "Taxa de amostragem WAV fora da faixa (4000..192000 Hz).";
        return false;
    }

    const int outChannels = channels == 1 ? 1 : 2;
    size_t bytesPerSample = 0;
    if (formatTag == 1) { // PCM
        if (bitsPerSample == 8) bytesPerSample = 1;
        else if (bitsPerSample == 16) bytesPerSample = 2;
        else if (bitsPerSample == 24) bytesPerSample = 3;
        else if (bitsPerSample == 32) bytesPerSample = 4;
        else {
            error = "Profundidade PCM WAV nao suportada (" + std::to_string(bitsPerSample) + " bits).";
            return false;
        }
    } else if (formatTag == 3) { // IEEE float
        if (bitsPerSample == 32) bytesPerSample = 4;
        else {
            error = "WAV IEEE Float requer 32 bits.";
            return false;
        }
    } else {
        error = "Formato WAV comprimido nao suportado diretamente (tag " + std::to_string(formatTag) + ").";
        return false;
    }

    const size_t frameBytes = size_t(channels) * bytesPerSample;
    const size_t frames = dataSize / frameBytes;
    if (frames == 0 || frames * size_t(outChannels) > MaxPcmSamples) {
        error = "WAV vazio ou excede o limite de memoria.";
        return false;
    }

    out.sampleRate = int(sampleRate);
    out.channels = outChannels;
    out.samples.resize(frames * size_t(outChannels));

    auto readSampleNorm = [&](const uint8_t* p) -> double {
        if (formatTag == 3) {
            float f = 0.0f;
            std::memcpy(&f, p, 4);
            return std::isfinite(f) ? double(f) : 0.0;
        }
        if (bitsPerSample == 8) {
            return (double(p[0]) - 128.0) / 128.0;
        }
        if (bitsPerSample == 16) {
            const int16_t s = int16_t(readU16Le(p));
            return double(s) / 32768.0;
        }
        if (bitsPerSample == 24) {
            int32_t v = int32_t(p[0]) | (int32_t(p[1]) << 8) | (int32_t(p[2]) << 16);
            if (v & 0x800000) v |= ~0xFFFFFF;
            return double(v) / 8388608.0;
        }
        const int32_t s = int32_t(readU32Le(p));
        return double(s) / 2147483648.0;
    };

    for (size_t f = 0; f < frames; ++f) {
        const uint8_t* framePtr = dataPtr + f * frameBytes;
        if (outChannels == 1) {
            out.samples[f] = floatToPcm16(readSampleNorm(framePtr));
        } else {
            out.samples[f * 2] = floatToPcm16(readSampleNorm(framePtr));
            out.samples[f * 2 + 1] = floatToPcm16(readSampleNorm(framePtr + bytesPerSample));
        }
    }
    return true;
}

bool decodeWavFile(const std::string& utf8Path, AudioPcmBuffer& out, std::string& error) {
    out = {};
    error.clear();
    if (utf8Path.empty()) {
        error = "Caminho de audio vazio.";
        return false;
    }
    std::ifstream file(std::filesystem::u8path(utf8Path), std::ios::binary | std::ios::ate);
    if (!file) {
        error = "Arquivo de audio nao encontrado: " + utf8Path;
        return false;
    }
    const auto endPos = file.tellg();
    if (endPos <= 0 || size_t(endPos) > MaxWavFileBytes) {
        error = "Tamanho de arquivo WAV invalido ou acima de 64 MB.";
        return false;
    }
    const size_t fileBytes = static_cast<size_t>(endPos);
    std::vector<uint8_t> raw(fileBytes);
    file.seekg(0, std::ios::beg);
    if (!file.read(reinterpret_cast<char*>(raw.data()), std::streamsize(raw.size()))) {
        error = "Falha ao ler arquivo WAV.";
        return false;
    }
    return decodeWavMemory(raw.data(), raw.size(), out, error);
}

bool synthesizeTonePcm(double frequencyHz, double durationMs, double volume0to100,
                       AudioWave wave, int sampleRate, AudioPcmBuffer& out, std::string& error) {
    out = {};
    error.clear();
    if (!std::isfinite(frequencyHz) || frequencyHz < 20.0 || frequencyHz > 20000.0) {
        error = "Frequencia fora da faixa (20..20000 Hz).";
        return false;
    }
    if (!std::isfinite(durationMs) || durationMs < 1.0 || durationMs > 30000.0) {
        error = "Duracao fora da faixa (1..30000 ms).";
        return false;
    }
    if (sampleRate < 8000 || sampleRate > 192000) {
        error = "Taxa de amostragem invalida.";
        return false;
    }
    const double gain = std::clamp(std::isfinite(volume0to100) ? volume0to100 : 50.0, 0.0, 100.0) / 100.0;
    const size_t count = std::max<size_t>(1, size_t(std::llround(durationMs * double(sampleRate) / 1000.0)));
    const size_t fadeSamples = std::min<size_t>(count / 2, size_t(sampleRate / 200)); // 5 ms anti-click ramp

    out.sampleRate = sampleRate;
    out.channels = 1;
    out.samples.resize(count);

    double phase = 0.0;
    const double phaseStep = frequencyHz / double(sampleRate);
    for (size_t i = 0; i < count; ++i) {
        double sample = 0.0;
        switch (wave) {
        case AudioWave::Square:
            sample = phase < 0.5 ? 1.0 : -1.0;
            break;
        case AudioWave::Saw:
            sample = (phase * 2.0) - 1.0;
            break;
        case AudioWave::Triangle:
            sample = phase < 0.5 ? ((phase * 4.0) - 1.0) : (((1.0 - phase) * 4.0) - 1.0);
            break;
        case AudioWave::Sine:
        default:
            sample = std::sin(phase * TwoPi);
            break;
        }
        double env = 1.0;
        if (fadeSamples > 0) {
            if (i < fadeSamples) env = double(i) / double(fadeSamples);
            else if (i >= count - fadeSamples) env = double(count - 1 - i) / double(fadeSamples);
        }
        out.samples[i] = floatToPcm16(sample * gain * env);
        phase += phaseStep;
        if (phase >= 1.0) phase -= std::floor(phase);
    }
    return true;
}

void installAudio(Program& p) {
    installAudioEnum(p, "AudioWave", {
        {"Sine", int64_t(AudioWave::Sine)},
        {"Square", int64_t(AudioWave::Square)},
        {"Saw", int64_t(AudioWave::Saw)},
        {"Triangle", int64_t(AudioWave::Triangle)}
    });

    if (!p.classes.count("audio")) {
        AudioClassBuilder audio(p, "Audio");
        audio.cls.audioSingleton = true;

        // Read/write master and microphone controls
        audio.prop("volume", "double", true);
        audio.prop("muted", "boolean", true);
        audio.prop("micvolume", "double", true);
        audio.prop("micmuted", "boolean", true);

        // Read-only telemetry & device metadata
        audio.prop("available", "boolean");
        audio.prop("peak", "double");
        audio.prop("devicename", "string");
        audio.prop("micavailable", "boolean");
        audio.prop("micpeak", "double");
        audio.prop("micdevicename", "string");
        audio.prop("activevoices", "long");
        audio.prop("lasterror", "string");

        // Per-application mixer
        audio.method("appvolume", "double", {{"target", "any"}});
        audio.method("setappvolume", "boolean", {{"target", "any"}, {"volume", "double"}});
        audio.method("appmuted", "boolean", {{"target", "any"}});
        audio.method("setappmuted", "boolean", {{"target", "any"}, {"muted", "boolean"}});

        // Fire-and-forget playback & synthesis
        audio.method("play", "boolean", {
            {"file", "string"},
            {"volume", "double", false, true, Value(100.0)},
            {"pan", "double", false, true, Value(0.0)}
        });
        audio.method("beep", "boolean", {
            {"frequency", "double", false, true, Value(880.0)},
            {"durationms", "double", false, true, Value(150.0)},
            {"volume", "double", false, true, Value(50.0)},
            {"wave", "long", false, true, Value(int64_t(0))}
        });
        audio.method("playpcm", "boolean", {
            {"samples", "short", true, false, Value(int64_t(0))},
            {"samplerate", "long"},
            {"channels", "long", false, true, Value(int64_t(1))},
            {"volume", "double", false, true, Value(100.0)},
            {"pan", "double", false, true, Value(0.0)}
        });
        audio.method("stopall", "");
    }

    if (!p.classes.count("sound")) {
        AudioClassBuilder snd(p, "Sound");
        snd.cls.soundClass = true;

        snd.prop("volume", "double", true);
        snd.prop("pan", "double", true);
        snd.prop("speed", "double", true);
        snd.prop("looping", "boolean", true);
        snd.prop("position", "double", true);

        snd.prop("playing", "boolean");
        snd.prop("paused", "boolean");
        snd.prop("loaded", "boolean");
        snd.prop("duration", "double");
        snd.prop("samplerate", "long");
        snd.prop("channels", "long");
        snd.prop("lasterror", "string");

        snd.method("load", "boolean", {{"file", "string"}});
        snd.method("loadpcm", "boolean", {
            {"samples", "short", true, false, Value(int64_t(0))},
            {"samplerate", "long"},
            {"channels", "long", false, true, Value(int64_t(1))}
        });
        snd.method("play", "boolean", {{"looping", "boolean", false, true, Value(false)}});
        snd.method("pause", "");
        snd.method("resume", "");
        snd.method("stop", "");
        snd.method("close", "");
    }
}

std::shared_ptr<SoundBinding> Runtime::createSoundBinding() {
    auto binding = std::make_shared<SoundBinding>();
    if (program_.audioService) {
        binding->handle = program_.audioService->createSound();
    } else {
        binding->lastError = "Servico de Audio indisponivel.";
    }
    return binding;
}

void Runtime::closeSoundBinding(SoundBinding& binding) noexcept {
    if (binding.handle) {
        try { binding.handle->close(); } catch (...) {}
        binding.handle.reset();
    }
}

void Runtime::snapshotAudio() {
    if (!program_.usesAudio && !audio_) return;
    if (!audio_) audio_ = std::make_shared<AudioRuntimeState>();
    if (program_.audioService) {
        audio_->snapshot = program_.audioService->snapshot();
    } else {
        audio_->snapshot = {};
    }
}

void Runtime::closeAudio() noexcept {
    if (program_.audioService) {
        try { program_.audioService->stopAll(); } catch (...) {}
    }
}

void Runtime::snapshotAudioWatch(Properties& target, const std::string& name) const {
    if (!program_.usesAudio && !audio_) return;
    const AudioSystemSnapshot s = audio_ ? audio_->snapshot : AudioSystemSnapshot{};
    const std::string& err = (audio_ && !audio_->lastError.empty()) ? audio_->lastError : s.lastError;
    target[name + ".available"] = s.available;
    target[name + ".volume"] = s.volume;
    target[name + ".muted"] = s.muted;
    target[name + ".peak"] = s.peak;
    target[name + ".devicename"] = encodeString(s.deviceName, program_.stringCode);
    target[name + ".micavailable"] = s.micAvailable;
    target[name + ".micvolume"] = s.micVolume;
    target[name + ".micmuted"] = s.micMuted;
    target[name + ".micpeak"] = s.micPeak;
    target[name + ".micdevicename"] = encodeString(s.micDeviceName, program_.stringCode);
    target[name + ".activevoices"] = s.activeVoices;
    target[name + ".lasterror"] = encodeString(err, program_.stringCode);
}

void Runtime::snapshotSoundWatch(Properties& target, const std::string& name, const ClassInstance& self) const {
    SoundSnapshot s{};
    std::string err;
    if (self && self->sound) {
        if (self->sound->handle) {
            s = self->sound->handle->snapshot();
            err = !self->sound->lastError.empty() ? self->sound->lastError : s.lastError;
        } else {
            err = self->sound->lastError;
        }
    }
    target[name + ".loaded"] = s.loaded;
    target[name + ".playing"] = s.playing;
    target[name + ".paused"] = s.paused;
    target[name + ".looping"] = s.looping;
    target[name + ".volume"] = s.volume;
    target[name + ".pan"] = s.pan;
    target[name + ".speed"] = s.speed;
    target[name + ".position"] = s.position;
    target[name + ".duration"] = s.duration;
    target[name + ".samplerate"] = s.sampleRate;
    target[name + ".channels"] = s.channels;
    target[name + ".lasterror"] = encodeString(err, program_.stringCode);
}

Value Runtime::audioCall(const Routine& routine, const std::vector<Expression>& arguments,
                         Location at, const ClassInstance& self) {
    if (!audio_) audio_ = std::make_shared<AudioRuntimeState>();

    auto evalArg = [&](size_t idx, const Value& def) -> Value {
        if (idx >= arguments.size() || !arguments[idx]) return def;
        return evaluate(arguments[idx]);
    };

    auto readShortArray = [&](size_t idx, const int16_t*& outPtr, size_t& outCount) {
        if (idx >= arguments.size() || !arguments[idx]) {
            throw Error(at, "Array Short() obrigatorio ausente.", ErrorCode::InvalidArgument);
        }
        auto slot = arraySlot(arguments[idx], arguments[idx]->at);
        if (!slot || !slot->buffer || slot->type != "short") {
            throw Error(arguments[idx]->at, "PlayPCM/LoadPCM requer array Short() de amostras PCM16.", ErrorCode::TypeMismatch);
        }
        outCount = slot->buffer->size();
        outPtr = outCount > 0 ? reinterpret_cast<const int16_t*>(slot->buffer->data()) : nullptr;
    };

    const auto& owner = routine.owner;
    const auto& member = routine.shortName;

    // --- Audio singleton ---
    if (owner == "audio") {
        auto svc = program_.audioService;
        if (member == "@get:available") return audio_->snapshot.available;
        if (member == "@get:volume") return audio_->snapshot.volume;
        if (member == "@get:muted") return audio_->snapshot.muted;
        if (member == "@get:peak") return audio_->snapshot.peak;
        if (member == "@get:devicename") return encodeString(audio_->snapshot.deviceName, program_.stringCode);
        if (member == "@get:micavailable") return audio_->snapshot.micAvailable;
        if (member == "@get:micvolume") return audio_->snapshot.micVolume;
        if (member == "@get:micmuted") return audio_->snapshot.micMuted;
        if (member == "@get:micpeak") return audio_->snapshot.micPeak;
        if (member == "@get:micdevicename") return encodeString(audio_->snapshot.micDeviceName, program_.stringCode);
        if (member == "@get:activevoices") return svc ? svc->snapshot().activeVoices : int64_t(0);
        if (member == "@get:lasterror") {
            const std::string& err = !audio_->lastError.empty() ? audio_->lastError : audio_->snapshot.lastError;
            return encodeString(err, program_.stringCode);
        }

        if (member == "@let:volume") {
            const double vol = checkedVolume(evalArg(0, 0.0), at);
            if (!svc) {
                audio_->lastError = "Servico de Audio indisponivel.";
                return int64_t(0);
            }
            if (svc->setVolume(vol)) {
                audio_->snapshot.volume = vol;
                audio_->lastError.clear();
            } else {
                audio_->lastError = svc->snapshot().lastError;
            }
            return int64_t(0);
        }
        if (member == "@let:muted") {
            const bool muted = truth(evalArg(0, false), at);
            if (!svc) {
                audio_->lastError = "Servico de Audio indisponivel.";
                return int64_t(0);
            }
            if (svc->setMuted(muted)) {
                audio_->snapshot.muted = muted;
                audio_->lastError.clear();
            } else {
                audio_->lastError = svc->snapshot().lastError;
            }
            return int64_t(0);
        }
        if (member == "@let:micvolume") {
            const double vol = checkedVolume(evalArg(0, 0.0), at);
            if (!svc) {
                audio_->lastError = "Servico de Audio indisponivel.";
                return int64_t(0);
            }
            if (svc->setMicVolume(vol)) {
                audio_->snapshot.micVolume = vol;
                audio_->lastError.clear();
            } else {
                audio_->lastError = svc->snapshot().lastError;
            }
            return int64_t(0);
        }
        if (member == "@let:micmuted") {
            const bool muted = truth(evalArg(0, false), at);
            if (!svc) {
                audio_->lastError = "Servico de Audio indisponivel.";
                return int64_t(0);
            }
            if (svc->setMicMuted(muted)) {
                audio_->snapshot.micMuted = muted;
                audio_->lastError.clear();
            } else {
                audio_->lastError = svc->snapshot().lastError;
            }
            return int64_t(0);
        }

        if (member == "appvolume") {
            std::string targetName;
            int64_t targetPid = 0;
            parseAppTarget(evalArg(0, int64_t(0)), program_.stringCode, at, targetName, targetPid);
            if (!svc) return -1.0;
            return svc->appVolume(targetName, targetPid);
        }
        if (member == "setappvolume") {
            std::string targetName;
            int64_t targetPid = 0;
            parseAppTarget(evalArg(0, int64_t(0)), program_.stringCode, at, targetName, targetPid);
            const double vol = checkedVolume(evalArg(1, 0.0), at);
            if (!svc) return false;
            return svc->setAppVolume(targetName, targetPid, vol);
        }
        if (member == "appmuted") {
            std::string targetName;
            int64_t targetPid = 0;
            parseAppTarget(evalArg(0, int64_t(0)), program_.stringCode, at, targetName, targetPid);
            if (!svc) return false;
            return svc->appMuted(targetName, targetPid);
        }
        if (member == "setappmuted") {
            std::string targetName;
            int64_t targetPid = 0;
            parseAppTarget(evalArg(0, int64_t(0)), program_.stringCode, at, targetName, targetPid);
            const bool muted = truth(evalArg(1, false), at);
            if (!svc) return false;
            return svc->setAppMuted(targetName, targetPid, muted);
        }

        if (member == "play") {
            const auto pathVal = detail::convert(evalArg(0, StringValue{}), "string", at);
            const std::string utf8 = resolveAudioPath(program_, stringToUtf8(std::get<StringValue>(pathVal), program_.stringCode, at));
            const double vol = checkedVolume(evalArg(1, 100.0), at);
            const double pan = checkedPan(evalArg(2, 0.0), at);
            if (!svc) {
                audio_->lastError = "Servico de Audio indisponivel.";
                return false;
            }
            const bool ok = svc->playFile(utf8, vol, pan);
            audio_->lastError = ok ? std::string{} : svc->snapshot().lastError;
            return ok;
        }
        if (member == "beep") {
            const double freq = checkedFinite(evalArg(0, 880.0), "Frequencia", at);
            const double durMs = checkedFinite(evalArg(1, 150.0), "Duracao", at);
            const double vol = checkedVolume(evalArg(2, 50.0), at);
            const int64_t waveInt = std::get<int64_t>(detail::convert(evalArg(3, int64_t(0)), "long", at));
            if (waveInt < 0 || waveInt > 3) {
                throw Error(at, "Forma de onda invalida (use AudioWave.Sine..Triangle).", ErrorCode::InvalidArgument);
            }
            AudioPcmBuffer pcm;
            std::string err;
            if (!synthesizeTonePcm(freq, durMs, vol, static_cast<AudioWave>(waveInt), DefaultBeepSampleRate, pcm, err)) {
                throw Error(at, err, ErrorCode::InvalidArgument);
            }
            if (!svc) {
                audio_->lastError = "Servico de Audio indisponivel.";
                return false;
            }
            const bool ok = svc->playPcm(pcm.samples.data(), pcm.samples.size(), pcm.sampleRate, pcm.channels, 100.0, 0.0);
            audio_->lastError = ok ? std::string{} : svc->snapshot().lastError;
            return ok;
        }
        if (member == "playpcm") {
            const int16_t* ptr = nullptr;
            size_t count = 0;
            readShortArray(0, ptr, count);
            const int64_t rate = std::get<int64_t>(detail::convert(evalArg(1, int64_t(44100)), "long", at));
            const int64_t ch = std::get<int64_t>(detail::convert(evalArg(2, int64_t(1)), "long", at));
            const double vol = checkedVolume(evalArg(3, 100.0), at);
            const double pan = checkedPan(evalArg(4, 0.0), at);
            if (rate < 4000 || rate > 192000) {
                throw Error(at, "SampleRate fora da faixa (4000..192000 Hz).", ErrorCode::InvalidArgument);
            }
            if (ch != 1 && ch != 2) {
                throw Error(at, "Channels deve ser 1 (mono) ou 2 (estereo).", ErrorCode::InvalidArgument);
            }
            if (!ptr || count == 0 || (ch == 2 && (count % 2) != 0) || count > MaxPcmSamples) {
                throw Error(at, "Buffer PCM16 vazio, impar para estereo ou acima do limite.", ErrorCode::InvalidArgument);
            }
            if (!svc) {
                audio_->lastError = "Servico de Audio indisponivel.";
                return false;
            }
            const bool ok = svc->playPcm(ptr, count, int(rate), int(ch), vol, pan);
            audio_->lastError = ok ? std::string{} : svc->snapshot().lastError;
            return ok;
        }
        if (member == "stopall") {
            if (svc) svc->stopAll();
            return int64_t(0);
        }

        throw Error(at, "Membro Audio desconhecido: " + member, ErrorCode::Internal);
    }

    // --- Sound instance ---
    if (owner == "sound") {
        if (!self || !self->sound) {
            throw Error(at, "Referencia Sound nao inicializada.", ErrorCode::Uninitialized);
        }
        auto& binding = *self->sound;
        if (!binding.handle && program_.audioService) {
            binding.handle = program_.audioService->createSound();
        }
        auto handle = binding.handle;

        if (member == "@get:volume") return handle ? handle->snapshot().volume : 100.0;
        if (member == "@get:pan") return handle ? handle->snapshot().pan : 0.0;
        if (member == "@get:speed") return handle ? handle->snapshot().speed : 1.0;
        if (member == "@get:looping") return handle ? handle->snapshot().looping : false;
        if (member == "@get:position") return handle ? handle->snapshot().position : 0.0;
        if (member == "@get:playing") return handle ? handle->snapshot().playing : false;
        if (member == "@get:paused") return handle ? handle->snapshot().paused : false;
        if (member == "@get:loaded") return handle ? handle->snapshot().loaded : false;
        if (member == "@get:duration") return handle ? handle->snapshot().duration : 0.0;
        if (member == "@get:samplerate") return handle ? handle->snapshot().sampleRate : int64_t(0);
        if (member == "@get:channels") return handle ? handle->snapshot().channels : int64_t(0);
        if (member == "@get:lasterror") {
            const std::string err = !binding.lastError.empty()
                                        ? binding.lastError
                                        : (handle ? handle->snapshot().lastError : std::string("Servico de Audio indisponivel."));
            return encodeString(err, program_.stringCode);
        }

        if (member == "@let:volume") {
            const double vol = checkedVolume(evalArg(0, 100.0), at);
            if (handle) handle->setVolume(vol);
            return int64_t(0);
        }
        if (member == "@let:pan") {
            const double pan = checkedPan(evalArg(0, 0.0), at);
            if (handle) handle->setPan(pan);
            return int64_t(0);
        }
        if (member == "@let:speed") {
            const double speed = checkedSpeed(evalArg(0, 1.0), at);
            if (handle) handle->setSpeed(speed);
            return int64_t(0);
        }
        if (member == "@let:looping") {
            const bool loop = truth(evalArg(0, false), at);
            if (handle) handle->setLooping(loop);
            return int64_t(0);
        }
        if (member == "@let:position") {
            const double pos = checkedFinite(evalArg(0, 0.0), "Position", at);
            if (pos < 0.0) {
                throw Error(at, "Position nao pode ser negativo.", ErrorCode::InvalidArgument);
            }
            if (handle) handle->setPosition(pos);
            return int64_t(0);
        }

        if (member == "load") {
            const auto pathVal = detail::convert(evalArg(0, StringValue{}), "string", at);
            const std::string utf8 = resolveAudioPath(program_, stringToUtf8(std::get<StringValue>(pathVal), program_.stringCode, at));
            if (!handle) {
                binding.lastError = "Servico de Audio indisponivel.";
                return false;
            }
            const bool ok = handle->loadFile(utf8);
            binding.lastError = ok ? std::string{} : handle->snapshot().lastError;
            return ok;
        }
        if (member == "loadpcm") {
            const int16_t* ptr = nullptr;
            size_t count = 0;
            readShortArray(0, ptr, count);
            const int64_t rate = std::get<int64_t>(detail::convert(evalArg(1, int64_t(44100)), "long", at));
            const int64_t ch = std::get<int64_t>(detail::convert(evalArg(2, int64_t(1)), "long", at));
            if (rate < 4000 || rate > 192000) {
                throw Error(at, "SampleRate fora da faixa (4000..192000 Hz).", ErrorCode::InvalidArgument);
            }
            if (ch != 1 && ch != 2) {
                throw Error(at, "Channels deve ser 1 (mono) ou 2 (estereo).", ErrorCode::InvalidArgument);
            }
            if (!ptr || count == 0 || (ch == 2 && (count % 2) != 0) || count > MaxPcmSamples) {
                throw Error(at, "Buffer PCM16 vazio, impar para estereo ou acima do limite.", ErrorCode::InvalidArgument);
            }
            if (!handle) {
                binding.lastError = "Servico de Audio indisponivel.";
                return false;
            }
            const bool ok = handle->loadPcm(ptr, count, int(rate), int(ch));
            binding.lastError = ok ? std::string{} : handle->snapshot().lastError;
            return ok;
        }
        if (member == "play") {
            const bool looping = truth(evalArg(0, false), at);
            if (!handle) {
                binding.lastError = "Servico de Audio indisponivel.";
                return false;
            }
            const bool ok = handle->play(looping);
            binding.lastError = ok ? std::string{} : handle->snapshot().lastError;
            return ok;
        }
        if (member == "pause") {
            if (handle) handle->pause();
            return int64_t(0);
        }
        if (member == "resume") {
            if (handle) handle->resume();
            return int64_t(0);
        }
        if (member == "stop") {
            if (handle) handle->stop();
            return int64_t(0);
        }
        if (member == "close") {
            if (handle) handle->close();
            binding.lastError.clear();
            return int64_t(0);
        }

        throw Error(at, "Membro Sound desconhecido: " + member, ErrorCode::Internal);
    }

    throw Error(at, "Rotina Audio desconhecida: " + routine.name, ErrorCode::Internal);
}

} // namespace pie
