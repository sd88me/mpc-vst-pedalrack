"""The front end's own parameters, after the circuit's (vst/params.json) in the VST order: TAP TEMPO, the preset buttons and
the naming keyboard. The engine never sees them. vst/params.lock lists them too: append only."""

KB_CHARS = "1234567890QWERTYUIOPASDFGHJKLZXCVBNM-"
KB_KEYS = [("kb_" + ("dash" if c == "-" else c.lower()), "Key " + c) for c in KB_CHARS] + [
    ("kb_space", "Key Space"), ("kb_bksp", "Key Delete"), ("kb_shift", "Key Shift"), ("kb_cancel", "Key Cancel"),
    ("kb_save", "Key Save")]
LOCAL = [("tap", "Tap Tempo"), ("fav_add", "Save Preset"), ("fav_del", "Delete Preset"), ("fav_name", "Preset Name"),
         ("kb_open", "Keyboard")] + KB_KEYS

FAV_SLOTS = 64          # user presets in the PRESET menu, after the factory ones
FAV_NAME_MAX = 20       # "U01 " + 20 fills a VST program name

# parameters a preset does not hold: OUTPUT, the effect switch, SYNC and its division, R OUT, MIDI NOTES (the user's setup)
NOT_IN_PRESETS = {"output", "effect", "sync", "div", "rout", "notes"}
