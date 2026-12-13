#include "core/state_json.h"

#include <climits>
#include <cmath>
#include <cstddef>
#include <string_view>
#include <utility>

namespace tt {

using json::Value;

int laneIndex(const std::string& name) {
    for (int i = 0; i < kLanes; ++i)
        if (name == kLaneNames[static_cast<std::size_t>(i)]) return i;
    return -1;
}

// ====================================================================================================== writing

namespace {

// A non-finite number is not JSON: null (the reader takes null back as NaN only inside Feat).
Value numV(double d) { return std::isfinite(d) ? Value(d) : Value(); }

Value numArray(const double* p, std::size_t n) {
    Value a = Value::array();
    for (std::size_t i = 0; i < n; ++i) a.push(numV(p[i]));
    return a;
}

Value intArray(const std::vector<int>& v) {
    Value a = Value::array();
    for (int x : v) a.push(Value(x));
    return a;
}

Value laneNameOrNull(int lane) {
    return lane >= 0 && lane < kLanes ? Value(kLaneNames[static_cast<std::size_t>(lane)]) : Value();
}

}  // namespace

Value toJson(const Feat& f) {
    Value o = Value::object();
    o.set("lowR", numV(f.lowR));
    o.set("centroid", numV(f.centroid));
    o.set("flat", numV(f.flat));
    o.set("conf", numV(f.conf));
    o.set("f0", numV(f.f0));
    o.set("attack", numV(f.attack));
    o.set("rise", numV(f.rise));
    o.set("decay", numV(f.decay));
    o.set("dur", numV(f.dur));
    o.set("low", numArray(f.low.data(), f.low.size()));
    o.set("nb", numArray(f.nb.data(), f.nb.size()));
    o.set("fresh", numV(f.fresh));
    o.set("lowNew", numV(f.lowNew));
    return o;
}

Value toJson(const Slice& s) {
    Value o = Value::object();
    o.set("id", Value(s.id));
    o.set("start", Value(s.start));
    o.set("end", Value(s.end));
    o.set("auto", laneNameOrNull(s.autoLane));
    o.set("cls", laneNameOrNull(s.cls));
    o.set("off", Value(s.off));
    o.set("fav", Value(s.fav));
    o.set("strength", numV(s.strength));
    o.set("pre", numV(s.pre));
    o.set("feat", toJson(s.feat));
    o.set("fv", numArray(s.fv.data(), s.fv.size()));
    o.set("score", numV(s.score));
    return o;
}

static Value curveJson(const std::vector<CurvePt>& pts) {
    Value a = Value::array();
    for (const CurvePt& p : pts) {
        Value o = Value::object();
        o.set("x", numV(p.x));
        o.set("y", numV(p.y));
        a.push(std::move(o));
    }
    return a;
}

Value toJson(const State& s) {
    Value o = Value::object();
    o.set("bpm", numV(s.bpm));
    o.set("bars", Value(s.bars));
    o.set("swing", numV(s.swing));
    o.set("swingGrid", Value(s.swingGrid));
    o.set("tight", numV(s.tight));
    o.set("sens", numV(s.sens));
    o.set("push", numV(s.push));
    o.set("style", Value(s.style));
    o.set("skel", numV(s.skel));
    o.set("hat", Value(s.hat));
    o.set("rolls", numV(s.rolls));
    o.set("tempoLock", Value(s.tempoLock));
    o.set("kitSize", Value(s.kitSize));
    Value kit = Value::array();
    for (const auto& lane : s.kit) kit.push(intArray(lane));
    o.set("kit", std::move(kit));
    Value snd = Value::array();
    for (const Snd& n : s.snd) {
        Value e = Value::object();
        e.set("pitch", numV(n.pitch));
        e.set("decay", numV(n.decay));
        e.set("tone", numV(n.tone));
        e.set("space", numV(n.space));
        snd.push(std::move(e));
    }
    o.set("snd", std::move(snd));
    Value tape = Value::object();
    tape.set("amt", numV(s.tape.amt));
    tape.set("rev", numV(s.tape.rev));
    tape.set("rat", numV(s.tape.rat));
    tape.set("pitch", numV(s.tape.pitch));
    Value tl = Value::array();
    for (bool b : s.tape.lanes) tl.push(Value(b));
    tape.set("lanes", std::move(tl));
    o.set("tape", std::move(tape));
    Value dirt = Value::object();
    dirt.set("amt", numV(s.dirt.amt));
    dirt.set("ch", Value(s.dirt.ch));
    o.set("dirt", std::move(dirt));
    Value lanes = Value::array();
    for (const LaneState& l : s.lanes) {
        Value e = Value::object();
        e.set("db", numV(l.db));
        e.set("mute", Value(l.mute));
        e.set("lock", Value(l.lock));
        e.set("busy", numV(l.busy));
        lanes.push(std::move(e));
    }
    o.set("lanes", std::move(lanes));
    Value curves = Value::object();
    curves.set("density", curveJson(s.curves.density));
    curves.set("offbeat", curveJson(s.curves.offbeat));
    curves.set("repeat", curveJson(s.curves.repeat));
    o.set("curves", std::move(curves));
    Value forced = Value::array();
    for (const auto& lane : s.forced) {
        Value a = Value::array();
        for (int8_t v : lane) a.push(v < 0 ? Value() : Value(static_cast<int>(v)));
        forced.push(std::move(a));
    }
    o.set("forced", std::move(forced));
    return o;
}

Value toJson(const RSet& r) {
    Value out = Value::array();
    for (const RLane& lane : r) {
        Value o = Value::object();
        for (int k = 0; k < kRKeys; ++k)
            o.set(kRKeyNames[static_cast<std::size_t>(k)], numArray(lane.k[static_cast<std::size_t>(k)].data(), kMaxSteps));
        out.push(std::move(o));
    }
    return out;
}

Value toJson(const Rhythm& r) {
    Value o = Value::object();
    o.set("bpm", Value(r.bpm));
    o.set("fit", numV(r.fit));
    Value base = Value::object();
    for (int l = 0; l < kLanes; ++l) {
        const auto& row = r.base[static_cast<std::size_t>(l)];
        base.set(kLaneNames[static_cast<std::size_t>(l)], numArray(row.data(), row.size()));
    }
    o.set("base", std::move(base));
    return o;
}

Value toJson(const Pattern& p) {
    Value o = Value::object();
    o.set("steps", Value(p.steps));
    o.set("sd", numV(p.sd));
    o.set("dur", numV(p.dur));
    Value lanes = Value::array();
    for (const LanePattern& lp : p.lanes) {
        Value l = Value::object();
        Value on = Value::array(), rep = Value::array(), hits = Value::array();
        for (uint8_t b : lp.on) on.push(Value(b != 0));
        for (uint8_t b : lp.rep) rep.push(Value(b != 0));
        for (const Hit& h : lp.hits) {
            Value e = Value::object();
            e.set("s", Value(h.s));
            e.set("t", numV(h.t));
            e.set("rep", Value(h.rep));
            e.set("forced", Value(h.forced));
            e.set("slice", h.slice >= 0 ? Value(h.slice) : Value());
            e.set("gain", numV(h.gain));
            e.set("rev", Value(h.rev));
            e.set("rat", Value(h.rat));
            e.set("rate", numV(h.rate));
            e.set("semis", Value(h.semis));
            if (h.roll != 0 || h.of != 0) {  // a roll note (dsp.js:813)
                e.set("roll", Value(h.roll));
                e.set("of", Value(h.of));
            }
            if (h.sub != 0) e.set("sub", Value(h.sub));  // a note of a grid part (dsp.js:799)
            hits.push(std::move(e));
        }
        l.set("on", std::move(on));
        l.set("rep", std::move(rep));
        l.set("hits", std::move(hits));
        lanes.push(std::move(l));
    }
    o.set("lanes", std::move(lanes));
    return o;
}

// ====================================================================================================== reading

namespace {

// Path of a value for error texts, built only when an error happens.
struct Path {
    const Path* up = nullptr;
    const char* key = nullptr;  // member name, or null for an array index
    long idx = 0;
};

void render(const Path* p, std::string& out) {
    if (!p) return;
    render(p->up, out);
    if (p->key) {
        if (!out.empty()) out += '.';
        out += p->key;
    } else {
        out += '[' + std::to_string(p->idx) + ']';
    }
}

class Reader {
public:
    std::string error;
    bool failed() const { return !error.empty(); }

    void fail(const Path* p, const std::string& msg) {
        if (!error.empty()) return;
        std::string path;
        render(p, path);
        error = (path.empty() ? std::string("value") : path) + ": " + msg;
    }

    // ---- values
    bool numberV(const Value& v, const Path* p, double& out) {
        if (!v.isNumber()) { fail(p, "expected a number"); return false; }
        out = v.asNum();
        return true;
    }
    bool intV(const Value& v, const Path* p, long lo, long hi, int& out) {
        if (!v.isNumber()) { fail(p, "expected an integer"); return false; }
        const double d = v.asNum();
        if (!(d == std::floor(d))) { fail(p, "expected an integer, got a fraction"); return false; }
        if (d < static_cast<double>(lo) || d > static_cast<double>(hi)) {
            fail(p, "integer out of range " + std::to_string(lo) + ".." + std::to_string(hi));
            return false;
        }
        out = static_cast<int>(d);
        return true;
    }
    bool boolV(const Value& v, const Path* p, bool& out) {
        if (!v.isBool()) { fail(p, "expected true or false"); return false; }
        out = v.asBool();
        return true;
    }
    bool stringV(const Value& v, const Path* p, std::string& out) {
        if (!v.isString()) { fail(p, "expected a string"); return false; }
        out = v.asStr();
        return true;
    }
    // array of exactly n elements, or false with an error
    bool arrayV(const Value& v, const Path* p, std::size_t n) {
        if (!v.isArray()) { fail(p, "expected an array"); return false; }
        if (v.size() != n) {
            fail(p, "expected an array of " + std::to_string(n) + " elements, got " + std::to_string(v.size()));
            return false;
        }
        return true;
    }
    bool objectV(const Value& v, const Path* p) {
        if (!v.isObject()) { fail(p, "expected an object"); return false; }
        return true;
    }

    // ---- members (absent: false without an error, the default stays)
    const Value* member(const Value& o, const char* key) { return o.find(key); }

    void num(const Value& o, const char* key, const Path* p, double& out) {
        if (const Value* v = member(o, key)) { Path q{p, key}; numberV(*v, &q, out); }
    }
    void integer(const Value& o, const char* key, const Path* p, long lo, long hi, int& out) {
        if (const Value* v = member(o, key)) { Path q{p, key}; intV(*v, &q, lo, hi, out); }
    }
    void boolean(const Value& o, const char* key, const Path* p, bool& out) {
        if (const Value* v = member(o, key)) { Path q{p, key}; boolV(*v, &q, out); }
    }
    void str(const Value& o, const char* key, const Path* p, std::string& out) {
        if (const Value* v = member(o, key)) { Path q{p, key}; stringV(*v, &q, out); }
    }
    // Present object / array member; null when absent or wrong (the latter with an error).
    const Value* object(const Value& o, const char* key, const Path* p, Path& q) {
        const Value* v = member(o, key);
        if (!v) return nullptr;
        q = Path{p, key};
        return objectV(*v, &q) ? v : nullptr;
    }
    const Value* array(const Value& o, const char* key, const Path* p, std::size_t n, Path& q) {
        const Value* v = member(o, key);
        if (!v) return nullptr;
        q = Path{p, key};
        return arrayV(*v, &q, n) ? v : nullptr;
    }

    // Fixed array of numbers.
    template <std::size_t N>
    void numArray(const Value& o, const char* key, const Path* p, std::array<double, N>& out, bool nullIsNaN = false) {
        Path q;
        const Value* a = array(o, key, p, N, q);
        if (!a) return;
        std::array<double, N> tmp = out;
        for (std::size_t i = 0; i < N; ++i) {
            Path e{&q, nullptr, static_cast<long>(i)};
            const Value& v = a->items()[i];
            if (nullIsNaN && v.isNull()) tmp[i] = std::nan("");
            else if (!numberV(v, &e, tmp[i])) return;
        }
        out = tmp;
    }
};

constexpr long kIntMax = INT_MAX;

void readFeat(Reader& r, const Value& o, const Path* p, Feat& f) {
    // Numbers of Feat may be null in the golden data (JS non-numbers): NaN.
    auto nn = [&](const char* key, double& out) {
        const Value* v = o.find(key);
        if (!v) return;
        if (v->isNull()) { out = std::nan(""); return; }
        Path q{p, key};
        r.numberV(*v, &q, out);
    };
    nn("lowR", f.lowR); nn("centroid", f.centroid); nn("flat", f.flat); nn("conf", f.conf); nn("f0", f.f0);
    nn("attack", f.attack); nn("rise", f.rise); nn("decay", f.decay); nn("dur", f.dur);
    r.numArray(o, "low", p, f.low, true);
    r.numArray(o, "nb", p, f.nb, true);
    nn("fresh", f.fresh); nn("lowNew", f.lowNew);
}

// A lane name field: null or absent = -1 when allowNull, a name otherwise.
void readLaneName(Reader& r, const Value& o, const char* key, const Path* p, bool allowNull, int& out) {
    const Value* v = o.find(key);
    if (!v) return;
    Path q{p, key};
    if (v->isNull() && allowNull) { out = -1; return; }
    if (!v->isString()) { r.fail(&q, allowNull ? "expected a lane name or null" : "expected a lane name"); return; }
    const int idx = laneIndex(v->asStr());
    if (idx < 0) { r.fail(&q, "unknown lane name"); return; }
    out = idx;
}

void readSlice(Reader& r, const Value& o, const Path* p, Slice& s) {
    if (!r.objectV(o, p)) return;
    r.integer(o, "id", p, 0, kIntMax, s.id);
    r.integer(o, "start", p, 0, kIntMax, s.start);
    r.integer(o, "end", p, 0, kIntMax, s.end);
    readLaneName(r, o, "auto", p, false, s.autoLane);
    readLaneName(r, o, "cls", p, true, s.cls);
    r.boolean(o, "off", p, s.off);
    r.boolean(o, "fav", p, s.fav);
    r.num(o, "strength", p, s.strength);
    r.num(o, "pre", p, s.pre);
    Path q;
    if (const Value* f = r.object(o, "feat", p, q)) readFeat(r, *f, &q, s.feat);
    r.numArray(o, "fv", p, s.fv);
    r.num(o, "score", p, s.score);
}

void readCurve(Reader& r, const Value& o, const char* key, const Path* p, std::vector<CurvePt>& out) {
    const Value* v = o.find(key);
    if (!v) return;
    Path q{p, key};
    if (!v->isArray()) { r.fail(&q, "expected an array"); return; }
    std::vector<CurvePt> tmp;
    tmp.reserve(v->size());
    for (std::size_t i = 0; i < v->size(); ++i) {
        Path e{&q, nullptr, static_cast<long>(i)};
        const Value& pt = v->items()[i];
        if (!r.objectV(pt, &e)) return;
        CurvePt c;
        r.num(pt, "x", &e, c.x);
        r.num(pt, "y", &e, c.y);
        if (r.failed()) return;
        tmp.push_back(c);
    }
    out = std::move(tmp);
}

void readState(Reader& r, const Value& o, State& s) {
    if (!r.objectV(o, nullptr)) return;
    r.num(o, "bpm", nullptr, s.bpm);
    if (!r.failed() && !(s.bpm > 0)) {
        const Path q{nullptr, "bpm"};
        r.fail(&q, "must be above 0");
    }
    r.integer(o, "bars", nullptr, 1, kMaxSteps / 16, s.bars);  // steps = bars * 16 <= kMaxSteps
    r.num(o, "swing", nullptr, s.swing);
    r.integer(o, "swingGrid", nullptr, 1, kMaxSteps, s.swingGrid);
    r.num(o, "tight", nullptr, s.tight);
    r.num(o, "sens", nullptr, s.sens);
    r.num(o, "push", nullptr, s.push);
    r.str(o, "style", nullptr, s.style);
    r.num(o, "skel", nullptr, s.skel);
    r.str(o, "hat", nullptr, s.hat);
    r.num(o, "rolls", nullptr, s.rolls);
    r.boolean(o, "tempoLock", nullptr, s.tempoLock);
    r.integer(o, "kitSize", nullptr, 0, kMaxSteps, s.kitSize);

    Path q;
    if (const Value* kit = r.array(o, "kit", nullptr, kLanes, q)) {
        for (int l = 0; l < kLanes && !r.failed(); ++l) {
            Path e{&q, nullptr, l};
            const Value& a = kit->items()[static_cast<std::size_t>(l)];
            if (!a.isArray()) { r.fail(&e, "expected an array"); break; }
            std::vector<int> ids;
            ids.reserve(a.size());
            for (std::size_t i = 0; i < a.size(); ++i) {
                Path ee{&e, nullptr, static_cast<long>(i)};
                int id = 0;
                if (!r.intV(a.items()[i], &ee, 0, kIntMax, id)) break;
                ids.push_back(id);
            }
            if (!r.failed()) s.kit[static_cast<std::size_t>(l)] = std::move(ids);
        }
    }
    if (const Value* snd = r.array(o, "snd", nullptr, kLanes, q)) {
        for (int l = 0; l < kLanes && !r.failed(); ++l) {
            Path e{&q, nullptr, l};
            const Value& n = snd->items()[static_cast<std::size_t>(l)];
            if (!r.objectV(n, &e)) break;
            Snd& d = s.snd[static_cast<std::size_t>(l)];
            r.num(n, "pitch", &e, d.pitch);
            r.num(n, "decay", &e, d.decay);
            r.num(n, "tone", &e, d.tone);
            r.num(n, "space", &e, d.space);
        }
    }
    if (const Value* tape = r.object(o, "tape", nullptr, q)) {
        r.num(*tape, "amt", &q, s.tape.amt);
        r.num(*tape, "rev", &q, s.tape.rev);
        r.num(*tape, "rat", &q, s.tape.rat);
        r.num(*tape, "pitch", &q, s.tape.pitch);
        Path ql;
        if (const Value* tl = r.array(*tape, "lanes", &q, kLanes, ql)) {
            for (int l = 0; l < kLanes; ++l) {
                Path e{&ql, nullptr, l};
                bool b = false;
                if (!r.boolV(tl->items()[static_cast<std::size_t>(l)], &e, b)) break;
                s.tape.lanes[static_cast<std::size_t>(l)] = b;
            }
        }
    }
    if (const Value* dirt = r.object(o, "dirt", nullptr, q)) {
        r.num(*dirt, "amt", &q, s.dirt.amt);
        r.str(*dirt, "ch", &q, s.dirt.ch);
        if (!r.failed() && s.dirt.ch != "soft" && s.dirt.ch != "hard" && s.dirt.ch != "fold") {
            Path qc{&q, "ch"};
            r.fail(&qc, "expected soft, hard or fold");
        }
    }
    if (const Value* lanes = r.array(o, "lanes", nullptr, kLanes, q)) {
        for (int l = 0; l < kLanes && !r.failed(); ++l) {
            Path e{&q, nullptr, l};
            const Value& n = lanes->items()[static_cast<std::size_t>(l)];
            if (!r.objectV(n, &e)) break;
            LaneState& d = s.lanes[static_cast<std::size_t>(l)];
            r.num(n, "db", &e, d.db);
            r.boolean(n, "mute", &e, d.mute);
            r.boolean(n, "lock", &e, d.lock);
            r.num(n, "busy", &e, d.busy);
        }
    }
    if (const Value* c = r.object(o, "curves", nullptr, q)) {
        readCurve(r, *c, "density", &q, s.curves.density);
        readCurve(r, *c, "offbeat", &q, s.curves.offbeat);
        readCurve(r, *c, "repeat", &q, s.curves.repeat);
    }
    if (const Value* f = r.array(o, "forced", nullptr, kLanes, q)) {
        for (int l = 0; l < kLanes && !r.failed(); ++l) {
            Path e{&q, nullptr, l};
            const Value& a = f->items()[static_cast<std::size_t>(l)];
            if (!r.arrayV(a, &e, kMaxSteps)) break;
            for (int st = 0; st < kMaxSteps; ++st) {
                Path ee{&e, nullptr, st};
                const Value& v = a.items()[static_cast<std::size_t>(st)];
                int x = -1;
                if (v.isNull()) x = -1;
                else if (!r.intV(v, &ee, 0, 1, x)) break;
                s.forced[static_cast<std::size_t>(l)][static_cast<std::size_t>(st)] = static_cast<int8_t>(x);
            }
        }
    }
}

void readRSet(Reader& r, const Value& a, RSet& out) {
    if (!r.arrayV(a, nullptr, kLanes)) return;
    for (int l = 0; l < kLanes && !r.failed(); ++l) {
        Path e{nullptr, nullptr, l};
        const Value& o = a.items()[static_cast<std::size_t>(l)];
        if (!r.objectV(o, &e)) return;
        for (int k = 0; k < kRKeys && !r.failed(); ++k) {
            const char* key = kRKeyNames[static_cast<std::size_t>(k)];
            Path q;
            const Value* arr = r.array(o, key, &e, kMaxSteps, q);
            if (!arr) continue;
            for (int st = 0; st < kMaxSteps; ++st) {
                Path ee{&q, nullptr, st};
                if (!r.numberV(arr->items()[static_cast<std::size_t>(st)], &ee,
                               out[static_cast<std::size_t>(l)].k[static_cast<std::size_t>(k)][static_cast<std::size_t>(st)]))
                    return;
            }
        }
    }
}

void readRhythm(Reader& r, const Value& o, Rhythm& out) {
    if (!r.objectV(o, nullptr)) return;
    r.integer(o, "bpm", nullptr, 0, kIntMax, out.bpm);
    r.num(o, "fit", nullptr, out.fit);
    Path q;
    if (const Value* base = r.object(o, "base", nullptr, q)) {
        for (int l = 0; l < kLanes && !r.failed(); ++l)
            r.numArray(*base, kLaneNames[static_cast<std::size_t>(l)], &q, out.base[static_cast<std::size_t>(l)]);
    }
}

void readBoolArray(Reader& r, const Value& o, const char* key, const Path* p, int n, std::vector<uint8_t>& out) {
    Path q;
    const Value* a = r.array(o, key, p, static_cast<std::size_t>(n), q);
    if (!a) return;
    std::vector<uint8_t> tmp(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) {
        Path e{&q, nullptr, i};
        bool b = false;
        if (!r.boolV(a->items()[static_cast<std::size_t>(i)], &e, b)) return;
        tmp[static_cast<std::size_t>(i)] = b ? 1 : 0;
    }
    out = std::move(tmp);
}

void readHit(Reader& r, const Value& o, const Path* p, int steps, Hit& h) {
    if (!r.objectV(o, p)) return;
    r.integer(o, "s", p, 0, steps > 0 ? steps - 1 : 0, h.s);
    r.num(o, "t", p, h.t);
    r.boolean(o, "rep", p, h.rep);
    r.boolean(o, "forced", p, h.forced);
    if (const Value* v = o.find("slice")) {
        Path q{p, "slice"};
        if (v->isNull()) h.slice = -1;
        else r.intV(*v, &q, 0, kIntMax, h.slice);
    }
    r.num(o, "gain", p, h.gain);
    r.boolean(o, "rev", p, h.rev);
    r.integer(o, "rat", p, 1, 3, h.rat);
    r.num(o, "rate", p, h.rate);
    r.integer(o, "semis", p, -kIntMax, kIntMax, h.semis);
    r.integer(o, "roll", p, 0, kIntMax, h.roll);
    r.integer(o, "of", p, 0, kIntMax, h.of);
    r.integer(o, "sub", p, 0, 2, h.sub);
}

void readPattern(Reader& r, const Value& o, Pattern& out) {
    if (!r.objectV(o, nullptr)) return;
    r.integer(o, "steps", nullptr, 0, kMaxSteps, out.steps);  // RSet has kMaxSteps steps
    r.num(o, "sd", nullptr, out.sd);
    r.num(o, "dur", nullptr, out.dur);
    Path q;
    if (const Value* lanes = r.array(o, "lanes", nullptr, kLanes, q)) {
        for (int l = 0; l < kLanes && !r.failed(); ++l) {
            Path e{&q, nullptr, l};
            const Value& lo = lanes->items()[static_cast<std::size_t>(l)];
            if (!r.objectV(lo, &e)) break;
            LanePattern& lp = out.lanes[static_cast<std::size_t>(l)];
            // on and rep are `steps` long; absent ones are filled with false so that the size always matches.
            if (lp.on.size() != static_cast<std::size_t>(out.steps)) lp.on.assign(static_cast<std::size_t>(out.steps), 0);
            if (lp.rep.size() != static_cast<std::size_t>(out.steps)) lp.rep.assign(static_cast<std::size_t>(out.steps), 0);
            readBoolArray(r, lo, "on", &e, out.steps, lp.on);
            readBoolArray(r, lo, "rep", &e, out.steps, lp.rep);
            if (const Value* hv = lo.find("hits")) {
                Path ph{&e, "hits"};
                if (!hv->isArray()) { r.fail(&ph, "expected an array"); break; }
                std::vector<Hit> hits;
                hits.reserve(hv->size());
                for (std::size_t i = 0; i < hv->size(); ++i) {
                    Path eh{&ph, nullptr, static_cast<long>(i)};
                    Hit h;
                    readHit(r, hv->items()[i], &eh, out.steps, h);
                    if (r.failed()) break;
                    hits.push_back(h);
                }
                if (!r.failed()) lp.hits = std::move(hits);
            }
        }
    }
}

template <typename T, typename Fn>
bool readInto(const Value& v, T& out, std::string& error, Fn fn) {
    Reader r;
    T tmp = out;
    fn(r, v, tmp);
    if (r.failed()) {
        error = r.error;
        return false;
    }
    out = std::move(tmp);
    error.clear();
    return true;
}

}  // namespace

bool fromJson(const Value& v, State& out, std::string& error) {
    return readInto(v, out, error, [](Reader& r, const Value& x, State& t) { readState(r, x, t); });
}
bool fromJson(const Value& v, RSet& out, std::string& error) {
    return readInto(v, out, error, [](Reader& r, const Value& x, RSet& t) { readRSet(r, x, t); });
}
bool fromJson(const Value& v, Rhythm& out, std::string& error) {
    return readInto(v, out, error, [](Reader& r, const Value& x, Rhythm& t) { readRhythm(r, x, t); });
}
bool fromJson(const Value& v, Pattern& out, std::string& error) {
    return readInto(v, out, error, [](Reader& r, const Value& x, Pattern& t) { readPattern(r, x, t); });
}
bool fromJson(const Value& v, Feat& out, std::string& error) {
    return readInto(v, out, error, [](Reader& r, const Value& x, Feat& t) {
        if (r.objectV(x, nullptr)) readFeat(r, x, nullptr, t);
    });
}
bool fromJson(const Value& v, Slice& out, std::string& error) {
    // Copying the slice would copy data and rev: read into a metadata-only copy, then take the fields over.
    Slice meta;
    meta.id = out.id; meta.start = out.start; meta.end = out.end; meta.feat = out.feat; meta.autoLane = out.autoLane;
    meta.cls = out.cls; meta.off = out.off; meta.fav = out.fav; meta.strength = out.strength; meta.pre = out.pre;
    meta.fv = out.fv; meta.score = out.score;
    Reader r;
    readSlice(r, v, nullptr, meta);
    if (r.failed()) {
        error = r.error;
        return false;
    }
    meta.data = std::move(out.data);
    meta.rev = std::move(out.rev);
    out = std::move(meta);
    error.clear();
    return true;
}

}  // namespace tt
