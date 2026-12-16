#include "common/editor.hpp"
#include <clap/clap.h>
#include <algorithm>
#include <array>
#include <cstdio>
#include <stdexcept>

// Exercise the real CLAP event dispatcher without loading a DAW or window system.
namespace rg {
void* openEditor(Engine&, void*) { return nullptr; }
void closeEditor(void*) {}
void showEditor(void*, bool) {}
}

namespace {
struct Plugin {
    clap_host_t host{};
    const clap_plugin_t* plugin{};
    bool loaded{}, active{}, processing{};
    ~Plugin() {
        if (processing) plugin->stop_processing(plugin);
        if (active) plugin->deactivate(plugin);
        if (plugin) plugin->destroy(plugin);
        if (loaded) clap_entry.deinit();
    }
};

clap_event_param_value_t parameter(clap_id id, double value) {
    clap_event_param_value_t event{};
    event.header = {sizeof(event), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0};
    event.param_id = id;
    event.note_id = event.port_index = event.channel = event.key = -1;
    event.value = value;
    return event;
}

bool audibleAfterBypass(uint32_t unmuteAt, uint32_t noteAt) {
    Plugin instance;
    instance.host.clap_version = CLAP_VERSION;
    instance.host.name = "Test";
    instance.host.version = "1";
    instance.loaded = clap_entry.init("engine_tests");
    if (!instance.loaded) throw std::runtime_error("CLAP init failed");
    const auto* factory = static_cast<const clap_plugin_factory_t*>(
        clap_entry.get_factory(CLAP_PLUGIN_FACTORY_ID));
    const auto* desc = factory ? factory->get_plugin_descriptor(factory, 0) : nullptr;
    if (!desc) throw std::runtime_error("Missing CLAP descriptor");
    const auto* p = instance.plugin = factory->create_plugin(factory, &instance.host, desc->id);
    if (!p || !p->init(p)) throw std::runtime_error("CLAP plugin creation failed");
    const auto* params = static_cast<const clap_plugin_params_t*>(p->get_extension(p, CLAP_EXT_PARAMS));
    if (!params) throw std::runtime_error("Missing CLAP parameters");

    auto workers = parameter(rg::Workers, 1);
    auto bypass = parameter(rg::Bypass, 1);
    const clap_event_header_t* events[] = {&workers.header, &bypass.header};
    clap_input_events_t input{};
    input.ctx = events;
    input.size = [](const clap_input_events_t*) -> uint32_t { return 2; };
    input.get = [](const clap_input_events_t* list, uint32_t i) {
        return static_cast<const clap_event_header_t* const*>(list->ctx)[i];
    };
    params->flush(p, &input, nullptr);
    constexpr uint32_t frames = 2048;
    instance.active = p->activate(p, 32000, 1, frames);
    if (!instance.active) throw std::runtime_error("CLAP activation failed");
    instance.processing = p->start_processing(p);
    if (!instance.processing) throw std::runtime_error("Cannot start CLAP processing");

    std::array<float, frames> left{}, right{};
    float* channels[] = {left.data(), right.data()};
    clap_audio_buffer_t bus{};
    bus.channel_count = 2;
    bus.data32 = channels;
    clap_process_t block{};
    block.frames_count = frames;
    block.audio_outputs_count = 1;
    block.audio_outputs = &bus;
    block.steady_time = -1;
    if (p->process(p, &block) == CLAP_PROCESS_ERROR) throw std::runtime_error("Bypass failed");

    bypass.value = 0;
    bypass.header.time = unmuteAt;
    clap_event_midi_t note{};
    note.header = {sizeof(note), noteAt, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0};
    note.data[0] = 0x90;
    note.data[1] = 60;
    note.data[2] = 100;
    events[0] = &bypass.header;
    events[1] = &note.header;
    block.in_events = &input;
    if (p->process(p, &block) == CLAP_PROCESS_ERROR) throw std::runtime_error("Unbypass failed");
    auto audible = [](float v) { return std::abs(v) > 1.e-7f; };
    if (std::any_of(left.begin(), left.begin() + noteAt, audible))
        throw std::runtime_error("Note started before the event");
    const bool started = std::any_of(left.begin() + noteAt, left.end(), audible);
    block.in_events = nullptr;
    left.fill(0);
    if (p->process(p, &block) == CLAP_PROCESS_ERROR) throw std::runtime_error("Next block failed");
    return started && std::any_of(left.begin(), left.end(), audible);
}
}

void clapBypass() {
    if (!audibleAfterBypass(0, 1)) throw std::runtime_error("Control note at offset 1 was silent");
    const bool start = audibleAfterBypass(0, 0);
    const bool middle = audibleAfterBypass(1024, 1024);
    if (!start && !middle) throw std::runtime_error("Notes lost at offsets 0 and 1024 when disabling bypass");
    if (!start) throw std::runtime_error("Note at offset 0 lost when disabling bypass");
    if (!middle) throw std::runtime_error("Note at offset 1024 lost when disabling bypass");
}

#ifdef GRAND_BYPASS_TEST
int main() try {
    clapBypass();
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
#endif
