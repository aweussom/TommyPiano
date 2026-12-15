#pragma once
#include "flight.hpp"
#include <array>
#include <vector>

namespace grand::detail {

constexpr int maxPins=92, ports=maxPins+3;
using Ports=std::array<float,ports>;
struct Stereo { float l, r; };
struct Anchor { double length, diameter, mass; };
Anchor geometry(int midi);

struct Bridge {
    int first{};
    float a{}, b{};
    alignas(32) Ports response{};
    float xx{}, xv{}, vv{};
};

class Board {
    static constexpr int lanes=8;
    template<int n> void advanceBank(int part,bool room) noexcept;
    Bridge port(int first,float mix,double g2,double fs) const;
    struct alignas(32) Bank {
        float x[lanes]{}, v[lanes]{}, c[lanes]{}, s[lanes]{};
        float lv[lanes]{}, lx[lanes]{}, rv[lanes]{}, rx[lanes]{};
        float fv[lanes]{}, fx[lanes]{}, sv[lanes]{}, sx[lanes]{};
        float hallV[lanes]{},hallX[lanes]{},hallW[lanes]{},hallY[lanes]{};
    };
    struct ReflectionMode {
        float c{},s{},x{},y{},l{},r{};
    };
    std::vector<ReflectionMode> reflections;
    std::vector<float> reflectionMap;
    std::vector<Stereo> travel;
    std::size_t next{};
    struct alignas(32) Projection { float phi[lanes]{}; };
    int pins{},active{};
    std::vector<Projection> map;
    std::vector<Bank> bank;
    Ports gram[ports]{};
    int delay;
    Flight flight;
    float rate{},smooth{},shelf{},balance{};
    Stereo low{};
    Ports support{},cushion{},rail{};
    // Fixed partitions keep the order of every reduction independent of
    // how many workers own the partitions. Each writes separate cache lines.
    struct alignas(128) Partial {
        Ports velocity{};
        Flight::Signals tail{};
        Stereo hall{};
    };
public:
    alignas(64) Ports velocity{}, impulse{};
    explicit Board(int rate,double treble,double farMix,bool compact,bool room,double bodyMic);
    Bridge bridge(int note, double g2, double rate) const;
    Bridge bearing(int note,double g2,double fs) const;
    float exchange(const Bridge& b,float force,float& impulseOut) noexcept;
    void apply(const Bridge& b,float j) noexcept {
        impulse[b.first]+=b.a*j;
        impulse[b.first+1]+=b.b*j;
    }
    void knock(float momentum,int note=0) noexcept;
    static constexpr int livePins=16,partitions=16;
    void prepare() noexcept;
    void advance(int part,bool room) noexcept;
    Stereo finish(Stereo* outgoing,Stereo& reflected,Team& team) noexcept;
    Stereo microphone(Stereo pressure) noexcept;
    void advanceSilence(int frames) noexcept {
        flight.advanceSilence(frames);
        if (!reflections.empty()) next=(next+frames)%travel.size();
    }
    void reset() noexcept;
    double energy() const noexcept;
    double airEnergy() const noexcept;
    int modeCount() const noexcept;
private:
    Partial result[partitions]{};
};

class Room {
    struct Path {
        std::vector<float> line;
        std::size_t pos{};
        float feedback{}, state{}, other{};
        double offset{};
        double phaseSin{}, phaseCos{1}, stepSin{}, stepCos{}, excursion{};
        double rotate() noexcept {
            const double sine=phaseSin;
            phaseSin=sine*stepCos+phaseCos*stepSin;
            phaseCos=phaseCos*stepCos-sine*stepSin;
            return sine;
        }
    };
    struct Diffuser {
        std::vector<float> line;
        std::size_t pos{};
        float g{};
        float tick(float x) noexcept {
            const float y=line[pos]-g*x;
            line[pos]=x+g*y;
            if (++pos==line.size()) pos=0;
            return y;
        }
    };
    struct Reflection {
        int delay;
        float gain;
    };
    std::array<Path,16> paths;
    std::array<Diffuser,8> diffusion;
    std::array<Reflection,12> walls;
    std::vector<Stereo> history;
    int pos{},mask{};
    Stereo wallState{};
    Stereo longWave{};
    float loss, absorb, reflection, crossover;
public:
    explicit Room(int rate,bool farMics,double roomTime=1.72);
    void reset() noexcept;
    void advanceSilence(int frames) noexcept;
    Stereo step(Stereo direct,Stereo outgoing,float mix) noexcept;
};
} // namespace grand::detail
