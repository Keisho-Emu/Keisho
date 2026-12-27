// Hotplug slot assignment in osd::Input, driven by SDL virtual joysticks.
// SDL's Android backend polls for devices and reports new ids before it reports
// the ones that went, so a re-enumerated pad is ADDED before it is REMOVED.
#include "hw/bel_gun_calibration.h"
#include "hw/model2.h"
#include "osd/input.h"
#include "rom/game_db.h"

#include <cmath>
#include <cstdio>
#include <cstring>

using sm2::osd::Input;

namespace {

int g_failures = 0;

void expect(const char* test, const char* what, bool actual, bool expected)
{
    const bool ok = actual == expected;
    std::printf("%s %s: %s expected=%d actual=%d\n", ok ? "ok  " : "FAIL", test, what, expected, actual);
    g_failures += ok ? 0 : 1;
}

SDL_JoystickID attach(SDL_JoystickType type, int buttons = SDL_GAMEPAD_BUTTON_COUNT,
                      const char* name = "Test Device")
{
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type     = static_cast<Uint16>(type);
    desc.naxes    = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = static_cast<Uint16>(buttons);
    desc.name     = name;
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    if (id == 0) std::printf("attach failed: %s\n", SDL_GetError());
    return id;
}

void press(SDL_JoystickID id)
{
    SDL_Joystick* joystick = SDL_GetJoystickFromID(id);
    if (joystick != nullptr) SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, true);
    SDL_UpdateJoysticks();
}

void pump(Input& input)
{
    SDL_Event event;
    while (SDL_PollEvent(&event)) input.handle_event(event);
}

bool down(const Input& input, sm2::u32 player)
{
    return input.pad_physical_down(player, SDL_GAMEPAD_BUTTON_SOUTH);
}

void detach_all()
{
    int             count = 0;
    SDL_JoystickID* ids   = SDL_GetJoysticks(&count);
    for (int i = 0; i < count; ++i) SDL_DetachVirtualJoystick(ids[i]);
    SDL_free(ids);
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
}

void Gamepad_AddedBeforeOldOneRemoved_KeepsPlayerOne()
{
    const SDL_JoystickID old_id = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    Input input;
    input.init({});
    pump(input);

    const SDL_JoystickID new_id = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    SDL_DetachVirtualJoystick(old_id);
    pump(input);
    press(new_id);

    expect(__func__, "player 1 pressed", down(input, 0), true);
    expect(__func__, "player 2 pressed", down(input, 1), false);
    input.shutdown();
}

void Gamepad_SecondPlayersReenumerates_KeepsPlayerTwo()
{
    const SDL_JoystickID first  = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    const SDL_JoystickID old_id = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    Input input;
    input.init({});
    pump(input);

    const SDL_JoystickID new_id = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    SDL_DetachVirtualJoystick(old_id);
    pump(input);
    press(new_id);

    expect(__func__, "player 1 pressed", down(input, 0), false);
    expect(__func__, "player 2 pressed", down(input, 1), true);
    press(first);
    expect(__func__, "player 1 still works", down(input, 0), true);
    input.shutdown();
}

void Gamepad_SecondOnePluggedIn_LeavesPlayerOneAlone()
{
    const SDL_JoystickID first = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    Input input;
    input.init({});
    pump(input);

    const SDL_JoystickID second = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    pump(input);
    press(second);

    expect(__func__, "player 1 pressed", down(input, 0), false);
    expect(__func__, "player 2 pressed", down(input, 1), true);
    press(first);
    expect(__func__, "player 1 still works", down(input, 0), true);
    input.shutdown();
}

void Wheel_AddedBeforeOldOneRemoved_IsReopened()
{
    const SDL_JoystickID old_id = attach(SDL_JOYSTICK_TYPE_WHEEL);
    Input input;
    input.init({});
    pump(input);

    const SDL_JoystickID new_id = attach(SDL_JOYSTICK_TYPE_WHEEL);
    SDL_DetachVirtualJoystick(old_id);
    pump(input);
    press(new_id);

    expect(__func__, "wheel button seen", input.pressed_wheel_button() == SDL_GAMEPAD_BUTTON_SOUTH, true);
    input.shutdown();
}

/// Virtua Racing's three driving channels, as games.xml wires them.
sm2::rom::GameSpec racing()
{
    sm2::rom::GameSpec game;
    game.name   = "vr";
    game.inputs = sm2::rom::InputFlags::Vehicle;
    const auto wire = [&](sm2::usize i, sm2::rom::AnalogControl c, sm2::u8 lo, sm2::u8 hi, sm2::u8 rest) {
        game.analog[i].control = c;
        game.analog[i].minimum = lo;
        game.analog[i].maximum = hi;
        game.analog[i].rest    = rest;
    };
    wire(0, sm2::rom::AnalogControl::Steer, 0x30, 0xd0, 0x80);
    wire(1, sm2::rom::AnalogControl::Accel, 0x30, 0xcd, 0x30);
    wire(2, sm2::rom::AnalogControl::Brake, 0x30, 0xa7, 0x30);
    return game;
}

void set_axis(Input& input, SDL_JoystickID id, int axis, sm2::s16 value)
{
    SDL_SetJoystickVirtualAxis(SDL_GetJoystickFromID(id), axis, value);
    SDL_UpdateJoysticks();
    pump(input);
}

struct Driving { int steer, accel, brake; };
Driving drive(const Input& input)
{
    sm2::hw::Inputs in{};
    input.poll(&in, racing());
    return {in.analog[0], in.analog[1], in.analog[2]};
}

void full_right_and_floored(Input& input, SDL_JoystickID pad)
{
    set_axis(input, pad, SDL_GAMEPAD_AXIS_LEFTX, 32767);
    set_axis(input, pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767);
    set_axis(input, pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32767);
}

void expect_pad_drives(const char* test, const Input& input)
{
    const Driving d = drive(input);
    std::printf("     steer=%02X accel=%02X brake=%02X\n", d.steer, d.accel, d.brake);
    expect(test, "pad steers", d.steer > 0xc0, true);
    expect(test, "pad accelerates", d.accel > 0xc0, true);
    expect(test, "pad brakes", d.brake > 0x98, true);
}

void Racing_PadAlone_PadDrives()
{
    const SDL_JoystickID pad = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    Input input;
    input.init({});
    full_right_and_floored(input, pad);
    expect_pad_drives(__func__, input);
    input.shutdown();
}

void Racing_IdleUnknownDeviceBesidePad_PadDrives()
{
    const SDL_JoystickID pad = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    attach(SDL_JOYSTICK_TYPE_UNKNOWN);
    Input input;
    input.init({});
    full_right_and_floored(input, pad);
    expect_pad_drives(__func__, input);
    input.shutdown();
}

void Racing_ButtonlessSensorMovingBesidePad_PadDrives()
{
    const SDL_JoystickID pad    = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    const SDL_JoystickID sensor = attach(SDL_JOYSTICK_TYPE_UNKNOWN, 0);
    Input input;
    input.init({});
    full_right_and_floored(input, pad);
    set_axis(input, sensor, 0, -32768);
    expect_pad_drives(__func__, input);
    input.shutdown();
}

void Racing_UnknownWheelTurnedBesidePad_WheelDrives()
{
    const SDL_JoystickID pad   = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    const SDL_JoystickID wheel = attach(SDL_JOYSTICK_TYPE_UNKNOWN);
    Input input;
    input.init({});
    full_right_and_floored(input, pad);
    set_axis(input, wheel, 0, -32768);
    expect(__func__, "wheel steers left", drive(input).steer < 0x40, true);
    input.shutdown();
}

void Racing_UnknownWheelWithoutPad_WheelDrives()
{
    const SDL_JoystickID wheel = attach(SDL_JOYSTICK_TYPE_UNKNOWN, 0);
    Input input;
    input.init({});
    set_axis(input, wheel, 0, -32768);
    expect(__func__, "wheel steers left", drive(input).steer < 0x40, true);
    input.shutdown();
}

void Racing_TypedWheelBesidePad_WheelDrives()
{
    const SDL_JoystickID pad = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    attach(SDL_JOYSTICK_TYPE_WHEEL);
    Input input;
    input.init({});
    full_right_and_floored(input, pad);
    const int steer = drive(input).steer;
    expect(__func__, "wheel holds centre", steer > 0x78 && steer < 0x88, true);
    input.shutdown();
}

void Controller_OnlyIdleUnknownDevice_IsNotCounted()
{
    attach(SDL_JOYSTICK_TYPE_UNKNOWN);
    Input input;
    input.init({});
    expect(__func__, "has_controller (hides touch pad)", input.has_controller(), false);
    input.shutdown();
}

void Racing_SensorListedBeforeUnknownWheel_WheelTakesOver()
{
    const SDL_JoystickID pad = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    attach(SDL_JOYSTICK_TYPE_UNKNOWN, 0);
    const SDL_JoystickID wheel = attach(SDL_JOYSTICK_TYPE_UNKNOWN);
    Input input;
    input.init({});
    full_right_and_floored(input, pad);
    expect_pad_drives(__func__, input);
    if (SDL_GetJoystickFromID(wheel) != nullptr) set_axis(input, wheel, 0, -32768);
    expect(__func__, "wheel steers left", drive(input).steer < 0x40, true);
    input.shutdown();
}

void Racing_WheelThenSensorListed_WheelIsKept()
{
    const SDL_JoystickID wheel = attach(SDL_JOYSTICK_TYPE_UNKNOWN);
    attach(SDL_JOYSTICK_TYPE_UNKNOWN, 0);
    Input input;
    input.init({});
    set_axis(input, wheel, 0, -32768);
    expect(__func__, "wheel steers left", drive(input).steer < 0x40, true);
    input.shutdown();
}

/// The Odin 3 lists its virtual mouse as a joystick. Calibrated axes skip the
/// guess, so the mouse has to be refused outright.
void Racing_OdinVirtualMouseWithCalibratedAxes_PadDrives()
{
    const SDL_JoystickID pad = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    attach(SDL_JOYSTICK_TYPE_UNKNOWN, 0, "ODIN Station Virtual Mouse");
    Input::WheelSettings settings;
    settings.steer_axis = 0;
    Input input;
    input.init(settings);
    full_right_and_floored(input, pad);
    expect(__func__, "wheel open", input.wheel_axis_count() > 0, false);
    expect_pad_drives(__func__, input);
    input.shutdown();
}

int g_motor = 0;
bool SDLCALL record_rumble(void*, Uint16 low, Uint16) { g_motor = low; return true; }

void Rumble_UnconfirmedWheelBesidePad_PadStillRumbles()
{
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = "Rumble Pad";
    desc.Rumble = record_rumble;
    const SDL_JoystickID pad = SDL_AttachVirtualJoystick(&desc);
    attach(SDL_JOYSTICK_TYPE_UNKNOWN);
    Input input;
    input.init({});
    set_axis(input, pad, SDL_GAMEPAD_AXIS_LEFTX, 32767);
    g_motor = 0;
    input.update_pad_rumble(racing());
    expect(__func__, "pad motor runs", g_motor > 0, true);
    input.shutdown();
}

void Wheel_ButtonedGuessThenAnother_FirstIsKept()
{
    const SDL_JoystickID first = attach(SDL_JOYSTICK_TYPE_UNKNOWN);
    attach(SDL_JOYSTICK_TYPE_UNKNOWN);
    Input input;
    input.init({});
    press(first);
    expect(__func__, "first wheel's button seen", input.pressed_wheel_button() == SDL_GAMEPAD_BUTTON_SOUTH, true);
    input.shutdown();
}

/// Behind Enemy Lines' aim after a second of full right stick (and Button 1) while the
/// mouse pointer keeps moving by a pixel.
struct Aim { int before, after; bool trigger; };
Aim aim_right_with_restless_pointer(bool pad_player1, bool with_pad)
{
    static sm2::rom::GameDatabase games;
    if (games.empty()) expect(__func__, "games.xml loads", games.load(SM2_GAMES_XML), true);
    const sm2::rom::GameSpec& bel = *games.find("bel");
    SDL_Window* window = SDL_CreateWindow("test", 1000, 750, 0);
    const SDL_JoystickID pad = with_pad ? attach(SDL_JOYSTICK_TYPE_GAMEPAD) : 0;
    Input input;
    input.init({});
    input.set_pad_aim_player1(pad_player1);
    sm2::hw::Inputs in{};
    SDL_WarpMouseInWindow(window, 500, 375);
    SDL_PumpEvents();
    input.poll(&in, bel);
    const int before = in.analog[0];
    if (with_pad) {
        press(pad);
        set_axis(input, pad, SDL_GAMEPAD_AXIS_LEFTX, 32767);
    } else {
        SDL_WarpMouseInWindow(window, 900, 375);
    }
    for (int frame = 0; frame < 58; ++frame) {
        if (with_pad) SDL_WarpMouseInWindow(window, static_cast<float>(500 + (frame & 1)), 375);
        SDL_PumpEvents();
        input.poll(&in, bel);
    }
    input.shutdown();
    SDL_DestroyWindow(window);
    std::printf("     aim %02X -> %02X\n", before, in.analog[0]);
    return {before, in.analog[0], (in.in1 & Input::kButton1) == 0};
}

void Gun_PadPlayerOneOn_StickAimsDespitePointer()
{
    const Aim aim = aim_right_with_restless_pointer(true, true);
    expect(__func__, "aim reaches the right", aim.after > 0xf0, true);
    expect(__func__, "trigger fires", aim.trigger, true);
}

void Gun_PadPlayerOneOff_MovingPointerKeepsAim()
{
    const Aim aim = aim_right_with_restless_pointer(false, true);
    expect(__func__, "aim stays by the pointer", aim.after < 0x90, true);
}

void Gun_PadPlayerOneOnWithoutPad_MouseStillAims()
{
    const Aim aim = aim_right_with_restless_pointer(true, false);
    expect(__func__, "mouse aims right", aim.after > aim.before + 0x40, true);
}

void Config_PadPlayerOne_SurvivesSaveAndLoad()
{
    const char* path = "input_hotplug_test.ini";
    sm2::Config saved;
    saved.lightgun_pad_player1 = true;
    sm2::Config loaded;
    std::vector<std::string> problems;
    const bool ok = sm2::save_config(path, saved) && sm2::load_config(path, &loaded, &problems);
    std::remove(path);
    expect(__func__, "saved, read back", ok && problems.empty() && loaded.lightgun_pad_player1, true);
}

/// Where the game puts its sight, 0 to 2 across the picture, for a raw gun value.
float bel_sight(const std::vector<sm2::u8>& ram, sm2::usize origin, sm2::usize scale, int raw)
{
    float o = 0.0f;
    float s = 0.0f;
    std::memcpy(&o, ram.data() + origin, 4);
    std::memcpy(&s, ram.data() + scale, 4);
    return (static_cast<float>(raw) - o) / s;
}

void Bel_NoCalibration_FullRangeOneIsStored()
{
    std::vector<sm2::u8> ram(0x100000, 0);
    std::memset(ram.data() + 0xa8607, 0xff, 8);
    const bool seeded = sm2::hw::seed_bel_gun_calibration(ram);
    expect(__func__, "seeded", seeded, true);
    for (sm2::usize player = 0; player < 2; ++player) {
        expect(__func__, "MIN 00, DEL FF",
               ram[0xa8607 + player] == 0 && ram[0xa8609 + player] == 0
                   && ram[0xa860b + player] == 0xff && ram[0xa860d + player] == 0xff, true);
        const auto x = [&](int raw) { return bel_sight(ram, 0xa17d4 + player * 4, 0xa021c + player * 4, raw); };
        const auto y = [&](int raw) { return bel_sight(ram, 0xa2230 + player * 4, 0xa0224 + player * 4, raw); };
        expect(__func__, "x spans left to right",
               std::fabs(x(0)) < 0.02f && std::fabs(x(127) - 1) < 0.02f && std::fabs(x(255) - 2) < 0.02f, true);
        // Counted up from the bottom, as seen on hardware: raw FF is the top.
        expect(__func__, "y spans bottom to top",
               std::fabs(y(0)) < 0.02f && std::fabs(y(127) - 1) < 0.02f && std::fabs(y(255) - 2) < 0.02f, true);
    }
    expect(__func__, "seeded once", sm2::hw::seed_bel_gun_calibration(ram), false);
}

void Bel_OwnCalibration_IsKept()
{
    std::vector<sm2::u8> ram(0x100000, 0);
    const sm2::u8 own[8] = {0x10, 0x11, 0x12, 0x13, 0xd0, 0xd1, 0xd2, 0xd3};
    std::memcpy(ram.data() + 0xa8607, own, 8);
    const std::vector<sm2::u8> before = ram;
    expect(__func__, "seeded", sm2::hw::seed_bel_gun_calibration(ram), false);
    expect(__func__, "memory untouched", ram == before, true);
}

void Bel_OnePlayerCalibrated_OtherIsStillSeeded()
{
    std::vector<sm2::u8> ram(0x100000, 0);
    std::memset(ram.data() + 0xa8607, 0xff, 8);
    ram[0xa860b] = 0xd0;  // player 1: only DEL X differs from blank
    expect(__func__, "seeded", sm2::hw::seed_bel_gun_calibration(ram), true);
    expect(__func__, "player 1 kept", ram[0xa8607] == 0xff && ram[0xa8609] == 0xff
               && ram[0xa860b] == 0xd0 && ram[0xa860d] == 0xff, true);
    expect(__func__, "player 2 filled in", ram[0xa8608] == 0 && ram[0xa860a] == 0, true);
}

/// IN1 as Behind Enemy Lines sees it with one axis or button of the pad held.
sm2::u8 bel_in1(SDL_GamepadAxis axis, sm2::s16 value, int button = -1)
{
    static sm2::rom::GameDatabase games;
    if (games.empty()) expect(__func__, "games.xml loads", games.load(SM2_GAMES_XML), true);
    const SDL_JoystickID pad = attach(SDL_JOYSTICK_TYPE_GAMEPAD);
    Input input;
    input.init({});
    input.set_pad_aim_player1(true);
    pump(input);
    // A trigger's axis rests at its low end.
    set_axis(input, pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
    set_axis(input, pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
    if (axis != SDL_GAMEPAD_AXIS_INVALID) set_axis(input, pad, axis, value);
    if (button >= 0) {
        SDL_SetJoystickVirtualButton(SDL_GetJoystickFromID(pad), button, true);
        SDL_UpdateJoysticks();
    }
    sm2::hw::Inputs in{};
    input.poll(&in, *games.find("bel"));
    input.shutdown();
    detach_all();
    std::printf("     IN1 %02X\n", in.in1);
    return in.in1;
}

void Bel_StickAndDpad_NeverFire()
{
    expect(__func__, "stick down", bel_in1(SDL_GAMEPAD_AXIS_LEFTY, 32767) == 0xff, true);
    expect(__func__, "stick up", bel_in1(SDL_GAMEPAD_AXIS_LEFTY, -32768) == 0xff, true);
    expect(__func__, "d-pad down",
           bel_in1(SDL_GAMEPAD_AXIS_INVALID, 0, SDL_GAMEPAD_BUTTON_DPAD_DOWN) == 0xff, true);
}

void Bel_Triggers_RightIsGunLeftIsMissile()
{
    expect(__func__, "R2 is the gun alone", bel_in1(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 32767) == 0xfe, true);
    expect(__func__, "L2 is the missile alone", bel_in1(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 32767) == 0xef, true);
    expect(__func__, "A is the gun alone",
           bel_in1(SDL_GAMEPAD_AXIS_INVALID, 0, SDL_GAMEPAD_BUTTON_SOUTH) == 0xfe, true);
    expect(__func__, "B is the missile alone",
           bel_in1(SDL_GAMEPAD_AXIS_INVALID, 0, SDL_GAMEPAD_BUTTON_EAST) == 0xef, true);
}

}  // namespace

int main(int, char**)
{
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI, "0");
    // Held for the whole run: Input::shutdown() would otherwise end the subsystem.
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD | SDL_INIT_VIDEO)) {
        std::printf("SDL_Init: %s\n", SDL_GetError());
        return 2;
    }
    for (auto* test : {Gamepad_AddedBeforeOldOneRemoved_KeepsPlayerOne,
                       Gamepad_SecondPlayersReenumerates_KeepsPlayerTwo,
                       Gamepad_SecondOnePluggedIn_LeavesPlayerOneAlone,
                       Wheel_AddedBeforeOldOneRemoved_IsReopened,
                       Racing_PadAlone_PadDrives,
                       Racing_IdleUnknownDeviceBesidePad_PadDrives,
                       Racing_ButtonlessSensorMovingBesidePad_PadDrives,
                       Racing_UnknownWheelTurnedBesidePad_WheelDrives,
                       Racing_UnknownWheelWithoutPad_WheelDrives,
                       Racing_TypedWheelBesidePad_WheelDrives,
                       Controller_OnlyIdleUnknownDevice_IsNotCounted,
                       Racing_SensorListedBeforeUnknownWheel_WheelTakesOver,
                       Racing_WheelThenSensorListed_WheelIsKept,
                       Racing_OdinVirtualMouseWithCalibratedAxes_PadDrives,
                       Rumble_UnconfirmedWheelBesidePad_PadStillRumbles,
                       Wheel_ButtonedGuessThenAnother_FirstIsKept,
                       Gun_PadPlayerOneOn_StickAimsDespitePointer,
                       Gun_PadPlayerOneOff_MovingPointerKeepsAim,
                       Gun_PadPlayerOneOnWithoutPad_MouseStillAims,
                       Config_PadPlayerOne_SurvivesSaveAndLoad,
                       Bel_NoCalibration_FullRangeOneIsStored,
                       Bel_OwnCalibration_IsKept,
                       Bel_OnePlayerCalibrated_OtherIsStillSeeded,
                       Bel_StickAndDpad_NeverFire,
                       Bel_Triggers_RightIsGunLeftIsMissile}) {
        test();
        detach_all();
    }
    SDL_Quit();
    std::printf("%d failure(s)\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
