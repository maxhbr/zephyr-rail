---
theme: seriph
title: Zephyr Rail
layout: cover
background: /assets/Goat_willow_male_catkins.crop.1080p.jpg
class: text-center
preload: true
---

# Extreme Macro Photographpy with Zephyr

## [github.com/maxhbr/zephyr-rail](https://github.com/maxhbr/zephyr-rail)

---
layout: fact
---

## The Goal

# Extreme close up photography beyond 1:1 

---
layout: fact
---

## Why is that hard?

<style scoped>
  table {
    width: 60%;
    margin: auto;
    border-collapse: separate;
    border-spacing: 0;
    border: 2px solid #5d8392;
    border-radius: 12px;
    overflow: hidden;
    box-shadow: 0 4px 12px rgba(0, 0, 0, 0.15);
  }
  th {
    background: #5d8392;
    color: white;
    font-size: 1.1rem;
    padding: 0.75rem 2.5rem;
  }
  td {
    padding: 0.6rem 2.5rem;
    font-size: 1.15rem;
  }
  tbody tr:nth-child(even) {
    background: rgba(93, 131, 146, 0.08);
  }
  /* tbody tr:last-child {
    font-weight: bold;
  } */
</style>

<table>
  <thead>
    <tr><th>Objective</th><th>Depth of field</th></tr>
  </thead>
  <tbody>
    <tr><td>1:1 Macro Lens @ f/8</td><td>±480 µm</td></tr>
    <tr v-click><td>Microscope 1×</td><td>±440 µm</td></tr>
    <tr v-click><td>Microscope 10×</td><td>±3.5 µm</td></tr>
    <tr v-click><td>Microscope 50×</td><td>±0.9 µm</td></tr>
  </tbody>
</table>
* The depth of field of Mitutoyo M Plan Apo objectives

---
hide: true
---

<div class="absolute bottom-10 left-1/2 -translate-x-1/2 px-8 py-4 rounded-xl border-2 border-[#5d8392] bg-[#5d8392]/10 text-3xl font-bold">
  Solution: focus stacking
</div>

<!--
Closing the aperture lets less light through and increases the depth of field — meaning more of the object appears in focus at once.

But there’s a catch: diffraction.

Light behaves like a wave. When it passes through a very small opening, it spreads out. Instead of forming a perfectly sharp point, it creates a tiny blurry spot.

The smaller the aperture, the stronger this effect becomes.

So we have a trade-off:

    Wide aperture: Sharp details, but only a thin layer is in focus.

    Small aperture: More of the object is in focus, but fine details become blurry.

    Focus stacking: We keep the aperture wide enough to preserve fine details, take multiple images at different focus depths, and combine the sharp parts.

A simple way to say it in your lightning talk

    "Why not just close the aperture to get everything in focus? Because physics gets in the way. A smaller aperture gives us more depth of field, but it also causes diffraction — light spreads out and fine details become blurry.

    Focus stacking solves this trade-off: instead of taking one image where everything is a little blurry, we combine several images where different parts are perfectly sharp."

One-line takeaway for your slide:

"Closing the aperture trades sharpness for depth of field. Focus stacking gives us both."

A small technical nuance: diffraction exists at every aperture; it simply becomes more limiting as the aperture gets smaller.
-->

---

<SlidevVideo autoplay controls>
  <source src="./assets/video.mp4" type="video/mp4" />
</SlidevVideo>

---

# ✔ Zephyr [SMF](https://docs.zephyrproject.org/latest/services/smf/index.html#state-machine-framework)

The state is managed via [State Machine Framework](https://docs.zephyrproject.org/latest/services/smf/index.html#state-machine-framework):

![state machine](./assets/mermaid.StateMachine.svg)

---
layout: two-cols-header
---

<div class="faded">

# ✔ Zephyr [SMF](https://docs.zephyrproject.org/latest/services/smf/index.html#state-machine-framework)

</div>

# ✔ [Zephyr bus (zbus)](https://docs.zephyrproject.org/latest/services/zbus/index.html#zephyr-bus-zbus)

Holds a queue of events for the state machine to handle.

::left::

Header:

```c
enum event {
  EVENT_GO,
  // ...
  EVENT_STATUS,
};

struct event_msg {
  std::optional<event> evt;
  int value;
};

int event_pub(event event, int value);
```

::right::

Implementation:

```c
ZBUS_CHAN_DEFINE(event_msg_chan,
                 struct event_msg,
                 NULL, NULL, ZBUS_OBSERVERS(event_sub),
                 ZBUS_MSG_INIT(.evt = {}));

ZBUS_SUBSCRIBER_DEFINE(event_sub, 20);

static int event_pub(event event, int value) {
  LOG_DBG("send msg: event=%d with value=%d", event, value);
  struct event_msg msg = {event, value};
  return zbus_chan_pub(&event_msg_chan, &msg, K_MSEC(200));
}
```

---

<div class="faded">

# ✔ Zephyr [SMF](https://docs.zephyrproject.org/latest/services/smf/index.html#state-machine-framework)

# ✔ [Zephyr bus (zbus)](https://docs.zephyrproject.org/latest/services/zbus/index.html#zephyr-bus-zbus)

</div>

# ✔ Zephyr [Shell](https://docs.zephyrproject.org/latest/services/shell/index.html#shell)

For easy control via tty.

```
uart:~$ help
Available commands:
  cam      : cam commands
  clear    : Clear screen.
  date     : Date commands
  device   : Device commands
  devmem   : Read/write physical memory
  help     : Prints the help message.
  history  : Command history.
  kernel   : Kernel commands
  rail     : rail commands
  reboot   : Reboot the MCU.
  rem      : Ignore lines beginning with 'rem '
  resize   : Console gets terminal screen size or assumes default in case the
             readout fails. It must be executed after each terminal width change
             to ensure correct text display.
  retval   : Print return value of most recent command
  shell    : Useful, not Unix-like shell commands.
```

<div style="position: absolute; left: 0; right: 0; bottom: 0; height: 20%; background: linear-gradient(to bottom, rgba(255,255,255,0), white); z-index: 10; pointer-events: none;"></div>

---

<div class="faded">

# ✔ Zephyr [SMF](https://docs.zephyrproject.org/latest/services/smf/index.html#state-machine-framework)

# ✔ [Zephyr bus (zbus)](https://docs.zephyrproject.org/latest/services/zbus/index.html#zephyr-bus-zbus)

# ✔ Zephyr [Shell](https://docs.zephyrproject.org/latest/services/shell/index.html#shell)

</div>

# ✔ DTS + [Native simulator](https://docs.zephyrproject.org/latest/boards/native/native_sim/doc/index.html#native_sim)

The [Devicetree](https://docs.zephyrproject.org/latest/build/dts/index.html) abstraction allows to swap devboards and hardware.

The [native_sim](https://docs.zephyrproject.org/latest/boards/native/native_sim/doc/index.html#native_sim) is used for fast iteration and testing.

---
layout: image-right
image: assets/pcb.jpeg
---

<div class="faded" style="width: 200%; display: block;">

# ✔ Zephyr [SMF](https://docs.zephyrproject.org/latest/services/smf/index.html#state-machine-framework)

# ✔ [Zephyr bus (zbus)](https://docs.zephyrproject.org/latest/services/zbus/index.html#zephyr-bus-zbus)

# ✔ Zephyr [Shell](https://docs.zephyrproject.org/latest/services/shell/index.html#shell)

# ✔ DTS + [Native simulator](https://docs.zephyrproject.org/latest/boards/native/native_sim/doc/index.html#native_sim)

</div>

# ✔ Zephyr Drivers

Since 4.0.0, Zephyr has a [stepper driver API](https://docs.zephyrproject.org/latest/hardware/peripherals/stepper.html#steppers)

<div class="faded">

The 3.3V logic is shifted to 5V via an ULN2003A.

</div>

---
layout: image-right
image: assets/pairing.jpeg
---

<div class="faded" style="width: 200%; display: block;">

# ✔ Zephyr [SMF](https://docs.zephyrproject.org/latest/services/smf/index.html#state-machine-framework)

# ✔ [Zephyr bus (zbus)](https://docs.zephyrproject.org/latest/services/zbus/index.html#zephyr-bus-zbus)

# ✔ Zephyr [Shell](https://docs.zephyrproject.org/latest/services/shell/index.html#shell)

# ✔ DTS + [Native simulator](https://docs.zephyrproject.org/latest/boards/native/native_sim/doc/index.html#native_sim)

# ✔ Zephyr Drivers

</div>

# ✔ Bluetooth

Controlling the Camera via Bluetooth

<div class="faded">

Based on a blog post about reverse engineering of the bluetooth protocol of Sony cameras:
https://gregleeds.com/reverse-engineering-sony-camera-bluetooth/

</div>

---
layout: two-cols
---

<div class="faded">

# ✔ Zephyr [SMF](https://docs.zephyrproject.org/latest/services/smf/index.html#state-machine-framework)

# ✔ [Zephyr bus (zbus)](https://docs.zephyrproject.org/latest/services/zbus/index.html#zephyr-bus-zbus)

# ✔ Zephyr [Shell](https://docs.zephyrproject.org/latest/services/shell/index.html#shell)

# ✔ DTS + [Native simulator](https://docs.zephyrproject.org/latest/boards/native/native_sim/doc/index.html#native_sim)

# ✔ Zephyr Drivers

</div>

# ✔ Bluetooth + PWA

A Progressive Web App is used to control the rail.

::right::

<div class="h-full flex flex-col items-center justify-center gap-4">
  <div class="flex items-center gap-3 w-full justify-center">
    <div class="px-4 py-3 rounded-xl border-2 border-[#5d8392] text-sm text-center leading-tight">
      <div class="font-bold">Phone</div>
      <div class="opacity-60 text-xs">PWA</div>
    </div>
    <div class="flex flex-col items-center">
      <div class="text-xl text-[#5d8392]">⇄</div>
      <div class="text-[10px] opacity-60">BLE</div>
    </div>
    <div class="px-4 py-3 rounded-xl bg-[#5d8392] text-white text-sm text-center leading-tight">
      <div class="font-bold">Zephyr Rail</div>
      <div class="opacity-80 text-xs">MCU</div>
    </div>
    <div class="flex flex-col items-center">
      <div class="text-xl text-[#5d8392]">⇄</div>
      <div class="text-[10px] opacity-60">BLE</div>
    </div>
    <div class="px-4 py-3 rounded-xl border-2 border-[#5d8392] text-sm text-center leading-tight">
      <div class="font-bold">Camera</div>
      <div class="opacity-60 text-xs">Sony</div>
    </div>
  </div>
  <p style="opacity: 0.7; font-size: 0.8rem; margin: 0">PWA controls the rail and triggers the camera via the MCU</p>
</div>

---

## PWA (https://maxhbr.github.io/zephyr-rail/)

<style scoped>
    #wrap { width: 100%; height: 420px; padding: 0; overflow: hidden; }

    #frame { width:150%; height:150%; border:1px solid #ccc; border-radius:6px; }

    #frame {
        -ms-zoom: 0.66;
        -moz-transform: scale(0.66);
        -moz-transform-origin: 0 0;
        -o-transform: scale(0.66);
        -o-transform-origin: 0 0;
        -webkit-transform: scale(0.66);
        -webkit-transform-origin: 0 0;
    }
</style>


<div id=wrap>
<iframe src="https://maxhbr.github.io/zephyr-rail/#demo" title="Zephyr Rail demo" id="frame"></iframe>
</div>

---

<div class="faded">

# ✔ Zephyr [SMF](https://docs.zephyrproject.org/latest/services/smf/index.html#state-machine-framework)

# ✔ [Zephyr bus (zbus)](https://docs.zephyrproject.org/latest/services/zbus/index.html#zephyr-bus-zbus)

# ✔ Zephyr [Shell](https://docs.zephyrproject.org/latest/services/shell/index.html#shell)

# ✔ DTS + [Native simulator](https://docs.zephyrproject.org/latest/boards/native/native_sim/doc/index.html#native_sim)

# ✔ Zephyr Drivers

# ✔ Bluetooth + PWA

</div>

# ✔ Supported on NixOS

This Project is developed with NixOS Support using [github.com/nix-community/zephyr-nix](https://github.com/nix-community/zephyr-nix). This is providing a development and build environment.

---
layout: two-cols
---

# ✔ Zephyr [SMF](https://docs.zephyrproject.org/latest/services/smf/index.html#state-machine-framework)

# ✔ [Zephyr bus (zbus)](https://docs.zephyrproject.org/latest/services/zbus/index.html#zephyr-bus-zbus)

# ✔ Zephyr [Shell](https://docs.zephyrproject.org/latest/services/shell/index.html#shell)

# ✔ DTS + [Native simulator](https://docs.zephyrproject.org/latest/boards/native/native_sim/doc/index.html#native_sim)

# ✔ Zephyr Drivers

# ✔ Bluetooth + PWA

# ✔ Supported on NixOS

# ✔ ...

::right::

<div class="h-full flex items-center justify-center">
  <img src="./assets/zephyr-logo.png" alt="Zephyr logo" class="max-h-70 m-auto">
</div>

---
hide: true
---

# Hardware and 3D Printing

<!-- ![rail1](./assets/rail-1.png) -->
![rail2](./assets/rail-2.png)

---
hide: true
---

<div class="faded">

# Hardware and 3D Printing

</div>

# Software for focus stacking
- [github.com/maxhbr/myphoto](https://github.com/maxhbr/myphoto)
- [github.com/jackmitch/hugin](https://github.com/jackmitch/hugin) and  [github.com/jackmitch/enblend-enfuse](https://github.com/jackmitch/enblend-enfuse)
- [github.com/PetteriAimonen/focus-stack](https://github.com/PetteriAimonen/focus-stack)

---
hide: true
---

# In Action

![rail2](./assets/setup.jpeg)

---
layout: image
image: ./assets/Goat_willow_male_catkins.about_1.jpg
---

<h1 style="display: inline-block; color: black; background: rgba(255, 255, 255, 0.85); padding: 0.2em 0.5em; border-radius: 0.25em;">Example: Goat willow male catkins</h1>

---
layout: image
image: ./assets/Goat_willow_male_catkins.about_2.jpg
---

---
layout: image
image: ./assets/Goat_willow_male_catkins.1080p.jpg
---

---
layout: image
image: ./assets/Goat_willow_male_catkins.crop.1080p.jpg
---
