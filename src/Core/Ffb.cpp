#include "Ffb.h"
#include "Joystick.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <algorithm>
#include <cmath>

namespace pie {
namespace {
constexpr double pi = 3.14159265358979323846;

double wrapDegrees(double angle) {
    double r = std::fmod(angle, 360.0);
    if (r < 0.0) r += 360.0;
    return r == 360.0 ? 0.0 : r;
}

double checkedRange(const Value& value, double lo, double hi, const char* label, Location at) {
    const double n = number(value, at);
    if (!std::isfinite(n) || n < lo || n > hi)
        throw Error(at, std::string(label) + " fora da faixa.", ErrorCode::InvalidArgument);
    return n;
}

double checkedAngle(const Value& value, const char* label, Location at) {
    const double n = number(value, at);
    if (!std::isfinite(n))
        throw Error(at, std::string(label) + " requer numero finito.", ErrorCode::InvalidArgument);
    return wrapDegrees(n);
}

int64_t checkedIntRange(const Value& value, int64_t lo, int64_t hi, const char* label, Location at) {
    const auto n = std::get<int64_t>(value);
    if (n < lo || n > hi)
        throw Error(at, std::string(label) + " fora da faixa.", ErrorCode::InvalidArgument);
    return n;
}

void enumValues(Program& p, const std::string& name, std::initializer_list<const char*> values) {
    if (p.enums.count(name)) return;
    EnumInfo group;
    int64_t i = 0;
    for (const auto* member : values) {
        auto key = name + "." + lower(member);
        auto node = std::make_shared<Expr>();
        node->value = i;
        p.constants.emplace(key, ConstantInfo{"long", node, Value(i), {}, 2, name});
        group.members.push_back(key);
        ++i;
    }
    p.enums.emplace(name, std::move(group));
}

struct FfbBuilder {
    Program& p;
    std::string name;
    ClassInfo& cls;
    FfbBuilder(Program& program, const std::string& display) : p(program), name(lower(display)), cls(p.classes[name]) {
        cls.name = display;
    }
    std::string method(const std::string& member, const std::string& result,
                       std::initializer_list<std::pair<const char*, const char*>> args = {},
                       size_t requiredCount = SIZE_MAX, Value optionalDefault = int64_t(0)) {
        Routine r;
        r.name = name + "." + member;
        r.shortName = member;
        r.owner = name;
        r.function = !result.empty();
        r.memberPublic = true;
        r.ffbOutput = true;
        r.returnType = result;
        size_t idx = 0;
        for (auto [arg, type] : args) {
            Parameter param;
            param.name = arg;
            param.type = type;
            param.byRef = false;
            param.optional = idx >= requiredCount;
            if (param.optional) {
                param.defaultExpression = std::make_shared<Expr>();
                param.defaultExpression->value = optionalDefault;
                param.defaultValue = optionalDefault;
            }
            r.parameters.push_back(std::move(param));
            ++idx;
        }
        auto key = r.name;
        p.routines.emplace(key, std::move(r));
        return key;
    }
    void prop(const std::string& member, const std::string& type, bool write = false) {
        auto get = method("@get:" + member, type);
        auto set = write ? method("@set:" + member, "", {{"value", type.c_str()}}) : std::string{};
        cls.properties.emplace(member, ClassProperty{type, get, set, {}, {}});
    }
};

double computeForceMagnitude(const FfbOutputFrame& frame) {
    const double len = std::hypot(frame.forceX, frame.forceY);
    return len < 1e-12 ? 0.0 : std::min(len, 1.0);
}

double computeForceDirection(const FfbOutputFrame& frame) {
    const double len = std::hypot(frame.forceX, frame.forceY);
    if (len < 1e-12) return 0.0;
    return wrapDegrees(std::atan2(frame.forceX, -frame.forceY) * 180.0 / pi);
}

bool isConditionMember(std::string_view member) {
    return member == "centeroffset" || member == "deadband" || member == "positivecoefficient" ||
           member == "negativecoefficient" || member == "positivesaturation" || member == "negativesaturation";
}

Value readConditionMember(const FfbCondition& cond, std::string_view member) {
    if (member == "present") return cond.present;
    if (member == "centeroffset") return cond.centerOffset;
    if (member == "deadband") return cond.deadBand;
    if (member == "positivecoefficient") return cond.positiveCoefficient;
    if (member == "negativecoefficient") return cond.negativeCoefficient;
    if (member == "positivesaturation") return cond.positiveSaturation;
    if (member == "negativesaturation") return cond.negativeSaturation;
    return 0.0;
}

void writeConditionMember(FfbCondition& cond, std::string_view member, const Value& value, Location at) {
    if (member == "centeroffset") cond.centerOffset = checkedRange(value, -1.0, 1.0, "CenterOffset", at);
    else if (member == "deadband") cond.deadBand = checkedRange(value, 0.0, 1.0, "DeadBand", at);
    else if (member == "positivecoefficient") cond.positiveCoefficient = checkedRange(value, -1.0, 1.0, "PositiveCoefficient", at);
    else if (member == "negativecoefficient") cond.negativeCoefficient = checkedRange(value, -1.0, 1.0, "NegativeCoefficient", at);
    else if (member == "positivesaturation") cond.positiveSaturation = checkedRange(value, 0.0, 1.0, "PositiveSaturation", at);
    else if (member == "negativesaturation") cond.negativeSaturation = checkedRange(value, 0.0, 1.0, "NegativeSaturation", at);
    else throw Error(at, "Propriedade Condition desconhecida.", ErrorCode::Internal);
    cond.present = true;
}

bool frameHasActiveOutput(const FfbOutputFrame& frame, const FfbCaps& caps) {
    if (!caps.supported || !frame.enabled || frame.paused) return false;
    if (caps.effects[1] && (std::abs(frame.forceX) >= 1e-9 || (caps.axisCount >= 2 && std::abs(frame.forceY) >= 1e-9)))
        return true;
    for (const auto& [id, effect] : frame.effects) {
        if (effect.playing && effect.type >= 1 && effect.type <= 12 && caps.effects[size_t(effect.type)])
            return true;
    }
    return false;
}

} // namespace

void installFfbEnums(Program& p) {
    enumValues(p, "ffbaxis", {"X", "Y"});
    enumValues(p, "ffbeffectkind", {"None", "Constant", "Ramp", "Square", "Sine", "Triangle",
                                    "SawtoothUp", "SawtoothDown", "Spring", "Damper", "Inertia", "Friction", "Custom"});
}

void installFfbOutput(Program& p) {
    installFfbEnums(p);
    if (p.classes.count("ffboutput")) return;

    FfbBuilder ffb(p, "FfbOutput");
    for (auto m : {"supported", "acquired", "active"}) ffb.prop(m, "boolean");
    for (auto m : {"axiscount", "effectcount"}) ffb.prop(m, "long");
    for (auto m : {"status", "lasterror"}) ffb.prop(m, "string");
    for (auto m : {"forcemagnitude", "forcedirection"}) ffb.prop(m, "double");
    for (auto m : {"enabled", "paused", "autocenter"}) ffb.prop(m, "boolean", true);
    for (auto m : {"gain", "forcex", "forcey"}) ffb.prop(m, "double", true);
    ffb.method("supports", "boolean", {{"kind", "long"}});
    ffb.method("effectid", "long", {{"index", "long"}});
    ffb.method("effect", "ffboutputeffect", {{"id", "long"}});
    ffb.method("setforce", "", {{"x", "double"}, {"y", "double"}}, 1, Value(0.0));
    ffb.method("setforcepolar", "", {{"magnitude", "double"}, {"direction", "double"}});
    ffb.method("stopall", "");
    ffb.method("reset", "");
    ffb.method("clear", "");

    FfbBuilder effect(p, "FfbOutputEffect");
    for (auto m : {"exists", "playing"}) effect.prop(m, "boolean");
    for (auto m : {"type", "duration", "period", "attacktime", "fadetime"}) effect.prop(m, "long", true);
    for (auto m : {"magnitude", "direction", "phase", "gain", "offset", "startmagnitude", "endmagnitude",
                   "attacklevel", "fadelevel", "centeroffset", "deadband", "positivecoefficient",
                   "negativecoefficient", "positivesaturation", "negativesaturation"})
        effect.prop(m, "double", true);
    effect.method("condition", "ffboutputcondition", {{"axis", "long"}});
    effect.method("start", "", {{"loops", "long"}}, 0, Value(int64_t(1)));
    effect.method("startsolo", "", {{"loops", "long"}}, 0, Value(int64_t(1)));
    effect.method("stop", "");
    effect.method("free", "");

    FfbBuilder cond(p, "FfbOutputCondition");
    cond.prop("present", "boolean");
    for (auto m : {"centeroffset", "deadband", "positivecoefficient", "negativecoefficient",
                   "positivesaturation", "negativesaturation"})
        cond.prop(m, "double", true);
}

ClassInstance Runtime::joystickFfbObject(const std::shared_ptr<JoystickBinding>& binding, Location at) {
    if (!ffb_) ffb_ = std::make_shared<FfbRuntimeState>();
    if (binding && binding->instanceId > 0) {
        ffb_->bindings[binding->instanceId] = binding;
    }
    auto obj = std::make_shared<ClassObject>();
    obj->type = "ffboutput";
    obj->initialized = true;
    obj->at = at;
    obj->joystick = binding;
    obj->nativeHandle = binding ? binding->instanceId : 0;
    return obj;
}

Value Runtime::ffbOutputCall(const Routine& routine, const std::vector<Expression>& args, Location at, const ClassInstance& self) {
    if (!self) throw Error(at, "Instancia FFB ausente.", ErrorCode::Uninitialized);
    if (worker_) throw Error(at, "Joystick.FFB pertence ao Loop Principal.");
    tick(at);
    if (!ffb_) ffb_ = std::make_shared<FfbRuntimeState>();

    std::vector<Value> values;
    values.reserve(routine.parameters.size());
    for (size_t i = 0; i < routine.parameters.size(); ++i) {
        const auto& param = routine.parameters[i];
        values.push_back(i < args.size() && args[i] ? detail::convert(evaluate(args[i]), param.type, at) : param.defaultValue);
    }

    auto text = [&](const std::string& s) { return encodeString(s, program_.stringCode, at); };
    auto view = [&](const std::string& type, int64_t handle) {
        auto obj = std::make_shared<ClassObject>();
        obj->type = type;
        obj->initialized = true;
        obj->at = at;
        obj->joystick = self->joystick;
        obj->nativeHandle = handle;
        return obj;
    };

    const auto& rawName = routine.shortName;
    const bool getter = rawName.rfind("@get:", 0) == 0;
    const bool setter = rawName.rfind("@set:", 0) == 0;
    const auto member = getter || setter ? rawName.substr(5) : rawName;

    const auto binding = self->joystick;
    const int instId = binding ? binding->instanceId : 0;
    const int ffbSlot = (binding && binding->connected) ? binding->device.ffbSlot : 0;
    if (binding && instId > 0) ffb_->bindings[instId] = binding;

    auto currentStatus = [&]() -> FfbSlotStatus {
        if (ffbSlot <= 0) {
            FfbSlotStatus st;
            st.status = (binding && binding->mode != JoystickBinding::Mode::Detached) ? "Disconnected" : "Unavailable";
            return st;
        }
        auto it = ffb_->snapshots.find(ffbSlot);
        if (it == ffb_->snapshots.end() && program_.ffbOutputService) {
            it = ffb_->snapshots.emplace(ffbSlot, program_.ffbOutputService->status(ffbSlot)).first;
        }
        return it == ffb_->snapshots.end() ? FfbSlotStatus{} : it->second;
    };

    auto frameRead = [&]() -> const FfbOutputFrame& {
        if (auto it = ffb_->working.find(instId); it != ffb_->working.end()) return it->second;
        if (auto it = ffb_->committed.find(instId); it != ffb_->committed.end()) return it->second;
        static const FfbOutputFrame empty;
        return empty;
    };

    auto frameWrite = [&]() -> FfbOutputFrame& {
        auto it = ffb_->working.find(instId);
        if (it == ffb_->working.end()) {
            auto base = ffb_->committed.find(instId);
            it = ffb_->working.emplace(instId, base != ffb_->committed.end() ? base->second : FfbOutputFrame{}).first;
        }
        it->second.activeSession = true;
        return it->second;
    };

    // --- FfbOutputCondition ---
    if (self->type == "ffboutputcondition") {
        const int effectId = int((self->nativeHandle >> 4) & 0xFF);
        const int axis = int(self->nativeHandle & 0xF);
        if (getter) {
            if (effectId < FfbMinEffectId || effectId > FfbMaxEffectId || axis < 0 || axis > 1) {
                return member == "present" ? Value(false) : Value(0.0);
            }
            const auto& frame = frameRead();
            auto found = frame.effects.find(effectId);
            if (found == frame.effects.end()) return member == "present" ? Value(false) : Value(0.0);
            return readConditionMember(found->second.conditions[size_t(axis)], member);
        }
        if (effectId < FfbMinEffectId || effectId > FfbMaxEffectId)
            throw Error(at, "ID de efeito FFB fora da faixa (1 a 255).", ErrorCode::InvalidArgument);
        if (axis < 0 || axis > 1)
            throw Error(at, "Eixo Condition requer FfbAxis.X ou FfbAxis.Y.", ErrorCode::InvalidArgument);
        auto& effect = frameWrite().effects[effectId];
        writeConditionMember(effect.conditions[size_t(axis)], member, values[0], at);
        return int64_t(0);
    }

    // --- FfbOutputEffect ---
    if (self->type == "ffboutputeffect") {
        const int effectId = int(self->nativeHandle & 0xFFFF);
        const bool validId = effectId >= FfbMinEffectId && effectId <= FfbMaxEffectId;

        if (member == "condition") {
            const auto axisVal = std::get<int64_t>(values[0]);
            const int axis = (axisVal == 0 || axisVal == 1) ? int(axisVal) : 0xF;
            const int64_t packed = (int64_t(validId ? effectId : 0) << 4) | int64_t(axis);
            return view("ffboutputcondition", packed);
        }
        if (getter) {
            const auto& frame = frameRead();
            auto found = validId ? frame.effects.find(effectId) : frame.effects.end();
            const FfbEffectSpec* e = found == frame.effects.end() ? nullptr : &found->second;
            if (member == "exists") return e != nullptr;
            if (member == "playing") return e && e->playing;
            if (!e) return detail::initial(routine.returnType);
            if (member == "type") return e->type;
            if (member == "duration") return e->duration;
            if (member == "period") return e->period;
            if (member == "attacktime") return e->attackTime;
            if (member == "fadetime") return e->fadeTime;
            if (member == "magnitude") return e->magnitude;
            if (member == "direction") return e->direction;
            if (member == "phase") return e->phase;
            if (member == "gain") return e->gain;
            if (member == "offset") return e->offset;
            if (member == "startmagnitude") return e->startMagnitude;
            if (member == "endmagnitude") return e->endMagnitude;
            if (member == "attacklevel") return e->attackLevel;
            if (member == "fadelevel") return e->fadeLevel;
            if (isConditionMember(member)) return readConditionMember(e->conditions[0], member);
            return detail::initial(routine.returnType);
        }
        if (!validId)
            throw Error(at, "ID de efeito FFB fora da faixa (1 a 255).", ErrorCode::InvalidArgument);

        if (member == "free") {
            frameWrite().effects.erase(effectId);
            return int64_t(0);
        }
        if (member == "stop") {
            auto& frame = frameWrite();
            if (auto it = frame.effects.find(effectId); it != frame.effects.end()) it->second.playing = false;
            return int64_t(0);
        }
        if (member == "start" || member == "startsolo") {
            const auto loops = checkedIntRange(values[0], 0, 255, "Loops", at);
            auto& frame = frameWrite();
            if (member == "startsolo") {
                for (auto& [otherId, other] : frame.effects) other.playing = false;
            }
            auto& effect = frame.effects[effectId];
            effect.playing = true;
            effect.solo = member == "startsolo";
            effect.loops = uint32_t(loops);
            ++effect.startRevision;
            return int64_t(0);
        }
        if (setter) {
            auto& effect = frameWrite().effects[effectId];
            if (member == "type") effect.type = checkedIntRange(values[0], 0, 12, "Type", at);
            else if (member == "duration") effect.duration = checkedIntRange(values[0], -1, 2147483647LL, "Duration", at);
            else if (member == "period") effect.period = checkedIntRange(values[0], 0, 2147483647LL, "Period", at);
            else if (member == "attacktime") effect.attackTime = checkedIntRange(values[0], 0, 2147483647LL, "AttackTime", at);
            else if (member == "fadetime") effect.fadeTime = checkedIntRange(values[0], 0, 2147483647LL, "FadeTime", at);
            else if (member == "magnitude") effect.magnitude = checkedRange(values[0], -1.0, 1.0, "Magnitude", at);
            else if (member == "direction") effect.direction = checkedAngle(values[0], "Direction", at);
            else if (member == "phase") effect.phase = checkedAngle(values[0], "Phase", at);
            else if (member == "gain") effect.gain = checkedRange(values[0], 0.0, 1.0, "Gain", at);
            else if (member == "offset") effect.offset = checkedRange(values[0], -1.0, 1.0, "Offset", at);
            else if (member == "startmagnitude") effect.startMagnitude = checkedRange(values[0], -1.0, 1.0, "StartMagnitude", at);
            else if (member == "endmagnitude") effect.endMagnitude = checkedRange(values[0], -1.0, 1.0, "EndMagnitude", at);
            else if (member == "attacklevel") effect.attackLevel = checkedRange(values[0], 0.0, 1.0, "AttackLevel", at);
            else if (member == "fadelevel") effect.fadeLevel = checkedRange(values[0], 0.0, 1.0, "FadeLevel", at);
            else if (isConditionMember(member)) writeConditionMember(effect.conditions[0], member, values[0], at);
            else throw Error(at, "Propriedade FFB Effect desconhecida: " + member, ErrorCode::Internal);
            return int64_t(0);
        }
        throw Error(at, "Metodo FFB Effect desconhecido: " + member, ErrorCode::Internal);
    }

    // --- FfbOutput (Joystick.FFB) ---
    if (member == "supports") {
        const auto kind = std::get<int64_t>(values[0]);
        const auto st = currentStatus();
        return st.caps.supported && kind >= 1 && kind <= 12 && st.caps.effects[size_t(kind)];
    }
    if (member == "effectid") {
        const auto index = std::get<int64_t>(values[0]);
        const auto& frame = frameRead();
        if (index < 1 || uint64_t(index) > frame.effects.size()) return int64_t(0);
        return int64_t(std::next(frame.effects.begin(), index - 1)->first);
    }
    if (member == "effect") {
        const auto id = std::get<int64_t>(values[0]);
        const int packedId = (id >= FfbMinEffectId && id <= FfbMaxEffectId) ? int(id) : 0;
        return view("ffboutputeffect", int64_t(packedId));
    }
    if (member == "setforce") {
        const double x = checkedRange(values[0], -1.0, 1.0, "ForceX", at);
        const double y = checkedRange(values[1], -1.0, 1.0, "ForceY", at);
        auto& frame = frameWrite();
        frame.forceX = x;
        frame.forceY = y;
        return int64_t(0);
    }
    if (member == "setforcepolar") {
        const double mag = checkedRange(values[0], 0.0, 1.0, "Magnitude", at);
        const double dir = checkedAngle(values[1], "Direction", at);
        const double rad = dir * pi / 180.0;
        auto& frame = frameWrite();
        frame.forceX = std::clamp(mag * std::sin(rad), -1.0, 1.0);
        frame.forceY = std::clamp(-mag * std::cos(rad), -1.0, 1.0);
        return int64_t(0);
    }
    if (member == "stopall") {
        auto& frame = frameWrite();
        frame.forceX = 0.0;
        frame.forceY = 0.0;
        for (auto& [id, effect] : frame.effects) effect.playing = false;
        ++frame.stopAllRevision;
        return int64_t(0);
    }
    if (member == "reset" || member == "clear") {
        auto& frame = frameWrite();
        const auto nextReset = frame.resetRevision + 1;
        frame = FfbOutputFrame{};
        frame.activeSession = true;
        frame.resetRevision = nextReset;
        return int64_t(0);
    }
    if (getter) {
        const auto st = currentStatus();
        const auto& frame = frameRead();
        if (member == "supported") return st.caps.supported;
        if (member == "axiscount") return int64_t(st.caps.axisCount);
        if (member == "acquired") return st.acquired;
        if (member == "status") return text(st.status);
        if (member == "lasterror") {
            auto it = ffb_->lastErrors.find(instId);
            return text(it != ffb_->lastErrors.end() && !it->second.empty() ? it->second : st.lastError);
        }
        if (member == "active") return frameHasActiveOutput(frame, st.caps);
        if (member == "effectcount") return int64_t(frame.effects.size());
        if (member == "enabled") return frame.enabled;
        if (member == "paused") return frame.paused;
        if (member == "gain") return frame.gain;
        if (member == "autocenter") return frame.autoCenter;
        if (member == "forcex") return frame.forceX;
        if (member == "forcey") return frame.forceY;
        if (member == "forcemagnitude") return computeForceMagnitude(frame);
        if (member == "forcedirection") return computeForceDirection(frame);
        return detail::initial(routine.returnType);
    }
    if (setter) {
        auto& frame = frameWrite();
        if (member == "enabled") frame.enabled = detail::strictBool(values[0], at);
        else if (member == "paused") frame.paused = detail::strictBool(values[0], at);
        else if (member == "autocenter") frame.autoCenter = detail::strictBool(values[0], at);
        else if (member == "gain") frame.gain = checkedRange(values[0], 0.0, 1.0, "Gain", at);
        else if (member == "forcex") frame.forceX = checkedRange(values[0], -1.0, 1.0, "ForceX", at);
        else if (member == "forcey") frame.forceY = checkedRange(values[0], -1.0, 1.0, "ForceY", at);
        else throw Error(at, "Propriedade FFB desconhecida: " + member, ErrorCode::Internal);
        return int64_t(0);
    }
    throw Error(at, "Membro FFB desconhecido: " + member, ErrorCode::Internal);
}

void Runtime::noteJoystickFfbDetached(int instanceId, int prevSlot) noexcept {
    if (!ffb_) return;
    if (prevSlot > 0) {
        auto activeIt = ffb_->activeSlots.find(instanceId);
        if (activeIt != ffb_->activeSlots.end() && activeIt->second == prevSlot) {
            ffb_->pendingReleaseSlots.insert(prevSlot);
            ffb_->activeSlots.erase(activeIt);
        }
    }
}

void Runtime::snapshotFfb() {
    if (!program_.usesFfbOutput && !program_.usesJoystick && !ffb_) return;
    if (!ffb_) ffb_ = std::make_shared<FfbRuntimeState>();
    ffb_->working = ffb_->committed;
    auto service = program_.ffbOutputService;
    if (!service) return;
    std::set<int> liveSlots;
    if (joystick_) {
        for (const auto& dev : joystick_->snapshot.devices) {
            if (dev.ffbSlot > 0) liveSlots.insert(dev.ffbSlot);
        }
    }
    for (auto it = ffb_->bindings.begin(); it != ffb_->bindings.end();) {
        if (auto binding = it->second.lock()) {
            if (binding->connected && binding->device.ffbSlot > 0) liveSlots.insert(binding->device.ffbSlot);
            ++it;
        } else {
            it = ffb_->bindings.erase(it);
        }
    }
    for (int slot : liveSlots) {
        ffb_->snapshots[slot] = service->status(slot);
    }
}

std::shared_ptr<FfbOutputBatch> Runtime::saveFfbWorking() const {
    if (!ffb_ || ffb_->working.empty()) return {};
    auto batch = std::make_shared<FfbOutputBatch>();
    batch->workingByInstance = ffb_->working;
    return batch;
}

void Runtime::restoreFfbWorking(const std::shared_ptr<FfbOutputBatch>& saved) {
    if (!ffb_) return;
    if (saved) ffb_->working = saved->workingByInstance;
    else ffb_->working.clear();
}

void Runtime::extractFfbOutputs() {
    if (!ffb_) return;
    std::shared_ptr<FfbOutputBatch> batch;
    std::set<int> activeSlots;
    for (const auto& [instId, frame] : ffb_->working) {
        if (!frame.activeSession) continue;
        int ffbSlot = 0;
        if (auto it = ffb_->bindings.find(instId); it != ffb_->bindings.end()) {
            if (auto binding = it->second.lock(); binding && binding->connected) {
                ffbSlot = binding->device.ffbSlot;
            }
        }
        if (ffbSlot > 0) activeSlots.insert(ffbSlot);
        if (!batch) batch = std::make_shared<FfbOutputBatch>();
        batch->entries.push_back(FfbOutputEntry{instId, ffbSlot, frame});
    }
    if (!ffb_->pendingReleaseSlots.empty()) {
        for (int slot : ffb_->pendingReleaseSlots) {
            if (!activeSlots.count(slot)) {
                if (!batch) batch = std::make_shared<FfbOutputBatch>();
                batch->releaseSlots.insert(slot);
            }
        }
        ffb_->pendingReleaseSlots.clear();
    }
    pending_.ffb = std::move(batch);
}

void Runtime::publishFfb(const CycleResult& result) {
    if (!ffb_ || !result.ffb) return;
    if (auto service = program_.ffbOutputService) {
        for (int slot : result.ffb->releaseSlots) {
            service->releaseSlot(slot);
            ffb_->snapshots[slot] = service->status(slot);
        }
    }
    for (const auto& entry : result.ffb->entries) {
        ffb_->committed[entry.instanceId] = entry.frame;
        if (entry.ffbSlot > 0) {
            ffb_->activeSlots[entry.instanceId] = entry.ffbSlot;
        }
        if (auto service = program_.ffbOutputService; service && entry.ffbSlot > 0) {
            std::string error;
            if (service->publish(entry.ffbSlot, entry.frame, error)) {
                ffb_->lastErrors[entry.instanceId].clear();
            } else if (!error.empty()) {
                ffb_->lastErrors[entry.instanceId] = std::move(error);
            }
            ffb_->snapshots[entry.ffbSlot] = service->status(entry.ffbSlot);
        }
    }
}

void Runtime::closeFfb() noexcept {
    if (auto service = program_.ffbOutputService) {
        try { service->releaseAll(); } catch (...) {}
    }
    if (ffb_) {
        ffb_->committed.clear();
        ffb_->working.clear();
        ffb_->snapshots.clear();
        ffb_->lastErrors.clear();
        ffb_->activeSlots.clear();
        ffb_->pendingReleaseSlots.clear();
    }
}

void Runtime::snapshotFfbWatchFor(Properties& target, const std::string& base, const std::shared_ptr<JoystickBinding>& bindingPtr, const JoystickBinding* effective) const {
    if (!ffb_ && !effective) return;
    auto text = [&](const std::string& s) { return encodeString(s, program_.stringCode); };
    const int instId = bindingPtr ? bindingPtr->instanceId : 0;
    const int ffbSlot = (effective && effective->connected) ? effective->device.ffbSlot : 0;
    FfbSlotStatus st;
    if (ffbSlot > 0 && ffb_) {
        if (auto stIt = ffb_->snapshots.find(ffbSlot); stIt != ffb_->snapshots.end()) st = stIt->second;
    } else if (effective && effective->mode != JoystickBinding::Mode::Detached && !effective->connected) {
        st.status = "Disconnected";
    }
    static const FfbOutputFrame emptyFrame;
    const FfbOutputFrame& fr = (ffb_ && instId > 0 && ffb_->committed.count(instId)) ? ffb_->committed.at(instId) : emptyFrame;
    std::string err = st.lastError;
    if (ffb_ && instId > 0) {
        if (auto errIt = ffb_->lastErrors.find(instId); errIt != ffb_->lastErrors.end() && !errIt->second.empty()) {
            err = errIt->second;
        }
    }
        target[base + "supported"] = st.caps.supported;
        target[base + "axiscount"] = int64_t(st.caps.axisCount);
        target[base + "acquired"] = st.acquired;
        target[base + "status"] = text(st.status);
        target[base + "lasterror"] = text(err);
        target[base + "enabled"] = fr.enabled;
        target[base + "paused"] = fr.paused;
        target[base + "active"] = frameHasActiveOutput(fr, st.caps);
        target[base + "gain"] = fr.gain;
        target[base + "autocenter"] = fr.autoCenter;
        target[base + "forcex"] = fr.forceX;
        target[base + "forcey"] = fr.forceY;
        target[base + "forcemagnitude"] = computeForceMagnitude(fr);
        target[base + "forcedirection"] = computeForceDirection(fr);
        target[base + "effectcount"] = int64_t(fr.effects.size());
        for (const auto& [id, e] : fr.effects) {
            const std::string eroot = base + "effect(" + std::to_string(id) + ").";
            target[eroot + "exists"] = true;
            target[eroot + "playing"] = e.playing;
            target[eroot + "type"] = e.type;
            target[eroot + "duration"] = e.duration;
            target[eroot + "period"] = e.period;
            target[eroot + "magnitude"] = e.magnitude;
            target[eroot + "direction"] = e.direction;
            target[eroot + "phase"] = e.phase;
            target[eroot + "gain"] = e.gain;
            target[eroot + "offset"] = e.offset;
            target[eroot + "startmagnitude"] = e.startMagnitude;
            target[eroot + "endmagnitude"] = e.endMagnitude;
            target[eroot + "attacklevel"] = e.attackLevel;
            target[eroot + "attacktime"] = e.attackTime;
            target[eroot + "fadelevel"] = e.fadeLevel;
            target[eroot + "fadetime"] = e.fadeTime;
            target[eroot + "centeroffset"] = e.conditions[0].centerOffset;
            target[eroot + "deadband"] = e.conditions[0].deadBand;
            target[eroot + "positivecoefficient"] = e.conditions[0].positiveCoefficient;
            target[eroot + "negativecoefficient"] = e.conditions[0].negativeCoefficient;
            target[eroot + "positivesaturation"] = e.conditions[0].positiveSaturation;
            target[eroot + "negativesaturation"] = e.conditions[0].negativeSaturation;
            for (int axis = 0; axis < 2; ++axis) {
                const std::string croot = eroot + "condition(" + std::to_string(axis) + ").";
                const auto& c = e.conditions[size_t(axis)];
                target[croot + "present"] = c.present;
                target[croot + "centeroffset"] = c.centerOffset;
                target[croot + "deadband"] = c.deadBand;
                target[croot + "positivecoefficient"] = c.positiveCoefficient;
                target[croot + "negativecoefficient"] = c.negativeCoefficient;
                target[croot + "positivesaturation"] = c.positiveSaturation;
                target[croot + "negativesaturation"] = c.negativeSaturation;
            }
        }
}

} // namespace pie
