#include "Joystick.h"
#include "Ffb.h"
#include "StringEncoding.h"
#include "ValueOps.h"
#include <algorithm>

namespace pie {
namespace {

constexpr std::array<const char*, 6> standardAxisNames{{"x", "y", "z", "rx", "ry", "rz"}};

int standardAxisIndex(std::string_view member) {
    for (size_t i = 0; i < standardAxisNames.size(); ++i) {
        if (member == standardAxisNames[i]) return int(i);
    }
    return -1;
}

bool parsePositiveIndex(std::string_view digits, int maxValue, int& out) {
    if (digits.empty() || digits.size() > 3 || digits[0] < '1' || digits[0] > '9') return false;
    int value = 0;
    for (char ch : digits) {
        if (ch < '0' || ch > '9') return false;
        value = value * 10 + (ch - '0');
    }
    if (value < 1 || value > maxValue) return false;
    out = value;
    return true;
}

bool isAxisMember(std::string_view member, int& axis1Based) {
    if (member.size() < 5 || member.substr(0, 4) != "axis") return false;
    return parsePositiveIndex(member.substr(4), JoystickMaxAxes, axis1Based);
}

struct JoystickBuilder {
    Program& p;
    std::string name;
    ClassInfo& cls;
    JoystickBuilder(Program& program, const std::string& display)
        : p(program), name(lower(display)), cls(p.classes[name]) {
        cls.name = display;
    }
    std::string method(const std::string& member, const std::string& result,
                       std::initializer_list<std::pair<const char*, const char*>> args = {},
                       size_t requiredCount = SIZE_MAX, Value optionalDefault = int64_t(1)) {
        Routine r;
        r.name = name + "." + member;
        r.shortName = member;
        r.owner = name;
        r.function = !result.empty();
        r.memberPublic = true;
        r.joystick = true;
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
    void prop(const std::string& member, const std::string& type) {
        auto get = method("@get:" + member, type);
        cls.properties.emplace(member, ClassProperty{type, get, {}, {}, {}});
    }
};

void resolveBinding(JoystickBinding& b, const JoystickSnapshot& snap) {
    b.connected = false;
    b.currentIndex = 0;
    b.device = {};
    if (b.mode == JoystickBinding::Mode::Detached) return;

    if (b.mode == JoystickBinding::Mode::ByIndex) {
        if (b.targetIndex >= 1 && size_t(b.targetIndex) <= snap.devices.size()) {
            b.connected = true;
            b.currentIndex = b.targetIndex;
            b.device = snap.devices[size_t(b.targetIndex - 1)];
            b.error.clear();
        } else {
            b.error = "Controle " + std::to_string(b.targetIndex) + " nao conectado.";
        }
        return;
    }

    if (b.mode == JoystickBinding::Mode::ById) {
        int seen = 0;
        for (size_t i = 0; i < snap.devices.size(); ++i) {
            const auto& dev = snap.devices[i];
            if (dev.vid == b.targetVid && dev.pid == b.targetPid) {
                if (++seen == b.targetOccurrence) {
                    b.connected = true;
                    b.currentIndex = int(i + 1);
                    b.device = dev;
                    b.error.clear();
                    return;
                }
            }
        }
        b.error = "Controle com VID/PID solicitado nao conectado.";
        return;
    }

    if (b.mode == JoystickBinding::Mode::ByPath) {
        for (size_t i = 0; i < snap.devices.size(); ++i) {
            const auto& dev = snap.devices[i];
            const std::string devNorm = !dev.normalizedPath.empty() ? dev.normalizedPath : lower(dev.path);
            if (!devNorm.empty() && devNorm == b.targetPath) {
                b.connected = true;
                b.currentIndex = int(i + 1);
                b.device = dev;
                b.error.clear();
                return;
            }
        }
        b.error = "Controle com Path solicitado nao conectado.";
    }
}

const JoystickDeviceSnapshot* deviceAt(const JoystickSnapshot& snap, int64_t index1Based) {
    if (index1Based < 1 || uint64_t(index1Based) > snap.devices.size()) return nullptr;
    return &snap.devices[size_t(index1Based - 1)];
}

} // namespace

bool isJoystickButtonMember(std::string_view member, int& button1Based) {
    if (member.size() < 7 || member.substr(0, 6) != "button") return false;
    return parsePositiveIndex(member.substr(6), JoystickMaxButtons, button1Based);
}

void installJoystick(Program& p) {
    installFfbOutput(p);
    if (p.classes.count("joystick")) return;
    JoystickBuilder joy(p, "Joystick");
    joy.cls.joystickDefault = true;

    for (auto member : {"attached", "connected", "hasffb"}) joy.prop(member, "boolean");
    for (auto member : {"count", "index", "vid", "pid", "axiscount", "buttoncount", "pov"}) joy.prop(member, "long");
    for (auto member : {"name", "path", "serialnumber", "lasterror"}) joy.prop(member, "string");
    for (auto axis : standardAxisNames) joy.prop(axis, "double");
    for (int i = 1; i <= JoystickMaxAxes; ++i) joy.prop("axis" + std::to_string(i), "double");
    for (int i = 1; i <= JoystickMaxButtons; ++i) joy.prop("button" + std::to_string(i), "boolean");
    joy.prop("ffb", "ffboutput");

    joy.method("devicename", "string", {{"index", "long"}});
    joy.method("devicevid", "long", {{"index", "long"}});
    joy.method("devicepid", "long", {{"index", "long"}});
    joy.method("devicepath", "string", {{"index", "long"}});
    joy.method("deviceserial", "string", {{"index", "long"}});
    joy.method("devicehasffb", "boolean", {{"index", "long"}});

    joy.method("attach", "boolean", {{"index", "long"}});
    joy.method("attachbyid", "boolean", {{"vid", "long"}, {"pid", "long"}, {"occurrence", "long"}}, 2, Value(int64_t(1)));
    joy.method("attachbypath", "boolean", {{"path", "string"}});
    joy.method("detach", "");
}

std::shared_ptr<JoystickBinding> Runtime::createJoystickBinding(bool isDefault) {
    if (!joystick_) joystick_ = std::make_shared<JoystickRuntimeState>();
    auto binding = std::make_shared<JoystickBinding>();
    binding->instanceId = joystick_->nextInstanceId++;
    binding->isDefault = isDefault;
    if (isDefault) {
        binding->mode = JoystickBinding::Mode::ByIndex;
        binding->targetIndex = 1;
        resolveBinding(*binding, joystick_->snapshot);
    }
    joystick_->instances.push_back(binding);
    return binding;
}

void Runtime::snapshotJoystick() {
    if (!program_.usesJoystick && !joystick_) return;
    if (!joystick_) joystick_ = std::make_shared<JoystickRuntimeState>();
    if (program_.joystickService) {
        joystick_->snapshot = program_.joystickService->snapshot();
    } else {
        joystick_->snapshot = {};
    }
    auto& list = joystick_->instances;
    list.erase(std::remove_if(list.begin(), list.end(), [](const auto& w) { return w.expired(); }), list.end());
    for (auto& weak : list) {
        if (auto binding = weak.lock()) {
            resolveBinding(*binding, joystick_->snapshot);
        }
    }
}

void Runtime::populateJoystickTemporal(InputFrame& frame) const {
    if (!joystick_) return;
    for (const auto& [key, sample] : joystick_->snapshot.buttonSamples) {
        frame.buttons[key] = sample;
    }
    for (const auto& dev : joystick_->snapshot.devices) {
        if (dev.deviceKey == 0) continue;
        for (size_t b = 0; b < dev.buttons.size(); ++b) {
            const auto key = joystickButtonKey(dev.deviceKey, int(b + 1));
            if (!frame.buttons.count(key)) {
                ButtonSample sample;
                sample.down = dev.buttons[b];
                sample.generation = dev.deviceKey;
                frame.buttons.emplace(key, sample);
            }
        }
    }
}

Value Runtime::joystickTemporalQuery(const ClassInstance& self, int button1Based, const std::string& function, double duration, Location at) const {
    if (!self || !self->joystick) {
        throw Error(at, "Referencia de Joystick nao inicializada.", ErrorCode::Uninitialized);
    }
    const auto& b = *self->joystick;
    if (!b.connected || b.device.deviceKey == 0 || button1Based < 1 || size_t(button1Based) > b.device.buttons.size()) {
        return temporal_->queryNeutral(function, duration, at);
    }
    const auto key = joystickButtonKey(b.device.deviceKey, button1Based);
    return temporal_->queryDynamic(function, key, duration, at);
}

Value Runtime::joystickCall(const Routine& routine, const std::vector<Expression>& args, Location at, const ClassInstance& self) {
    if (!self || !self->joystick) throw Error(at, "Instancia Joystick ausente.", ErrorCode::Uninitialized);
    if (worker_) throw Error(at, "Joystick pertence ao Loop Principal.");
    tick(at);
    if (!joystick_) joystick_ = std::make_shared<JoystickRuntimeState>();

    std::vector<Value> values;
    values.reserve(routine.parameters.size());
    for (size_t i = 0; i < routine.parameters.size(); ++i) {
        const auto& param = routine.parameters[i];
        values.push_back(i < args.size() && args[i] ? detail::convert(evaluate(args[i]), param.type, at) : param.defaultValue);
    }

    auto text = [&](const std::string& s) { return encodeString(s, program_.stringCode, at); };
    auto& snap = joystick_->snapshot;
    auto& b = *self->joystick;

    const auto& rawName = routine.shortName;
    const bool getter = rawName.rfind("@get:", 0) == 0;
    const auto member = getter ? rawName.substr(5) : rawName;

    // Inventory members
    if (member == "count") return int64_t(snap.devices.size());
    if (member == "devicename") {
        const auto* dev = deviceAt(snap, std::get<int64_t>(values[0]));
        return text(dev ? dev->name : std::string{});
    }
    if (member == "devicevid") {
        const auto* dev = deviceAt(snap, std::get<int64_t>(values[0]));
        return dev ? dev->vid : int64_t(0);
    }
    if (member == "devicepid") {
        const auto* dev = deviceAt(snap, std::get<int64_t>(values[0]));
        return dev ? dev->pid : int64_t(0);
    }
    if (member == "devicepath") {
        const auto* dev = deviceAt(snap, std::get<int64_t>(values[0]));
        return text(dev ? dev->path : std::string{});
    }
    if (member == "deviceserial") {
        const auto* dev = deviceAt(snap, std::get<int64_t>(values[0]));
        return text(dev ? dev->serialNumber : std::string{});
    }
    if (member == "devicehasffb") {
        const auto* dev = deviceAt(snap, std::get<int64_t>(values[0]));
        return dev ? dev->hasFfb : false;
    }

    // Lifecycle methods
    if (member == "attach") {
        const auto index = std::get<int64_t>(values[0]);
        if (index < 1 || index > 99) {
            b.error = "Indice de Joystick requer base 1 (1 a 99).";
            return false;
        }
        const int prevSlot = b.connected ? b.device.ffbSlot : 0;
        b.mode = JoystickBinding::Mode::ByIndex;
        b.targetIndex = int(index);
        b.targetVid = b.targetPid = 0;
        b.targetOccurrence = 1;
        b.targetPath.clear();
        resolveBinding(b, snap);
        if (prevSlot > 0 && (!b.connected || b.device.ffbSlot != prevSlot)) {
            noteJoystickFfbDetached(b.instanceId, prevSlot);
        }
        return b.connected;
    }
    if (member == "attachbyid") {
        const auto vid = std::get<int64_t>(values[0]);
        const auto pid = std::get<int64_t>(values[1]);
        const auto occ = std::get<int64_t>(values[2]);
        if (vid <= 0 || vid > 0xFFFF || pid <= 0 || pid > 0xFFFF) {
            b.error = "VID e PID devem estar entre 1 e 65535 (0xFFFF).";
            return false;
        }
        if (occ < 1 || occ > 99) {
            b.error = "Occurrence requer base 1.";
            return false;
        }
        const int prevSlot = b.connected ? b.device.ffbSlot : 0;
        b.mode = JoystickBinding::Mode::ById;
        b.targetIndex = 0;
        b.targetVid = vid;
        b.targetPid = pid;
        b.targetOccurrence = int(occ);
        b.targetPath.clear();
        resolveBinding(b, snap);
        if (prevSlot > 0 && (!b.connected || b.device.ffbSlot != prevSlot)) {
            noteJoystickFfbDetached(b.instanceId, prevSlot);
        }
        return b.connected;
    }
    if (member == "attachbypath") {
        const auto rawPath = stringToUtf8(std::get<StringValue>(values[0]), program_.stringCode, at);
        const auto norm = lower(rawPath);
        if (norm.empty()) {
            b.error = "Path de Joystick vazio.";
            return false;
        }
        const int prevSlot = b.connected ? b.device.ffbSlot : 0;
        b.mode = JoystickBinding::Mode::ByPath;
        b.targetIndex = 0;
        b.targetVid = b.targetPid = 0;
        b.targetOccurrence = 1;
        b.targetPath = norm;
        resolveBinding(b, snap);
        if (prevSlot > 0 && (!b.connected || b.device.ffbSlot != prevSlot)) {
            noteJoystickFfbDetached(b.instanceId, prevSlot);
        }
        return b.connected;
    }
    if (member == "detach") {
        const int prevSlot = b.connected ? b.device.ffbSlot : 0;
        b.mode = JoystickBinding::Mode::Detached;
        b.targetIndex = 0;
        b.targetVid = b.targetPid = 0;
        b.targetOccurrence = 1;
        b.targetPath.clear();
        b.connected = false;
        b.currentIndex = 0;
        b.device = {};
        b.error.clear();
        if (prevSlot > 0) {
            noteJoystickFfbDetached(b.instanceId, prevSlot);
        }
        return int64_t(0);
    }

    // Instance properties
    if (member == "attached") return b.mode != JoystickBinding::Mode::Detached;
    if (member == "connected") return b.connected;
    if (member == "index") return int64_t(b.currentIndex);
    if (member == "lasterror") return text(b.error);
    if (member == "ffb") return joystickFfbObject(self->joystick, at);

    if (member == "name") return text(b.connected ? b.device.name : std::string{});
    if (member == "path") return text(b.connected ? b.device.path : std::string{});
    if (member == "serialnumber") return text(b.connected ? b.device.serialNumber : std::string{});
    if (member == "vid") return b.connected ? b.device.vid : int64_t(0);
    if (member == "pid") return b.connected ? b.device.pid : int64_t(0);
    if (member == "hasffb") return b.connected && b.device.hasFfb;
    if (member == "axiscount") return int64_t(b.connected ? b.device.axisCount : 0);
    if (member == "buttoncount") return int64_t(b.connected ? b.device.buttonCount : 0);
    if (member == "pov") return b.connected ? b.device.pov : int64_t(0);

    if (int stdAxis = standardAxisIndex(member); stdAxis >= 0) {
        return b.connected ? b.device.standardAxes[size_t(stdAxis)] : 0.0;
    }
    int axis1 = 0;
    if (isAxisMember(member, axis1)) {
        if (!b.connected || size_t(axis1) > b.device.axes.size()) return 0.0;
        return b.device.axes[size_t(axis1 - 1)];
    }
    int btn1 = 0;
    if (isJoystickButtonMember(member, btn1)) {
        if (!b.connected || size_t(btn1) > b.device.buttons.size()) return false;
        return b.device.buttons[size_t(btn1 - 1)];
    }

    throw Error(at, "Membro Joystick desconhecido: " + member, ErrorCode::Internal);
}

void Runtime::snapshotJoystickWatch(Properties& target, const std::string& name, const ClassInstance& self) const {
    if (!joystick_) return;
    auto add = [&](const std::string& suffix, Value value) { target[name + "." + suffix] = std::move(value); };
    auto text = [&](const std::string& s) { return encodeString(s, program_.stringCode); };
    add("count", int64_t(joystick_->snapshot.devices.size()));
    JoystickBinding fallback;
    if (!self && name == "joystick") {
        fallback.isDefault = true;
        fallback.mode = JoystickBinding::Mode::ByIndex;
        fallback.targetIndex = 1;
        resolveBinding(fallback, joystick_->snapshot);
    }
    const auto& b = (self && self->joystick) ? *self->joystick : fallback;
    add("attached", b.mode != JoystickBinding::Mode::Detached);
    add("connected", b.connected);
    add("index", int64_t(b.currentIndex));
    add("lasterror", text(b.error));
    add("name", text(b.connected ? b.device.name : std::string{}));
    add("vid", b.connected ? b.device.vid : int64_t(0));
    add("pid", b.connected ? b.device.pid : int64_t(0));
    add("path", text(b.connected ? b.device.path : std::string{}));
    add("serialnumber", text(b.connected ? b.device.serialNumber : std::string{}));
    add("hasffb", b.connected && b.device.hasFfb);
    add("axiscount", int64_t(b.connected ? b.device.axisCount : 0));
    add("buttoncount", int64_t(b.connected ? b.device.buttonCount : 0));
    add("pov", b.connected ? b.device.pov : int64_t(0));
    for (size_t i = 0; i < standardAxisNames.size(); ++i) {
        add(standardAxisNames[i], b.connected ? b.device.standardAxes[i] : 0.0);
    }
    if (b.connected) {
        for (size_t i = 0; i < b.device.axes.size(); ++i) {
            add("axis" + std::to_string(i + 1), b.device.axes[i]);
        }
        for (size_t i = 0; i < b.device.buttons.size(); ++i) {
            add("button" + std::to_string(i + 1), bool(b.device.buttons[i]));
        }
    }
    snapshotFfbWatchFor(target, name + ".ffb.", self && self->joystick ? self->joystick : nullptr, &b);
}

} // namespace pie
