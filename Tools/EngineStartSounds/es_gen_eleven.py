"""Fresh ElevenLabs takes for the move-start ("gas") engine cues. Raw wavs land in Saved/EngineStartSounds/el_raw.
Key from ELEVENLABS_API_KEY or the project .env.local (never printed). Skips takes that already exist."""
import os, sys
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
OUT = os.path.join(ROOT, "Saved", "EngineStartSounds", "el_raw")
DRY = ("close exterior recording, dry, no music, no voices, no reverb tail, no horn, no tire screech, "
       "starts immediately at full presence")
PROMPTS = {
    "LightGas": "a 1940s military truck petrol inline-six engine idling then a sharp throttle blip and pull away, "
                "loose rattling exhaust, gearbox clunk into first gear, " + DRY,
    "GasMedium3": "a small WW2 light tank petrol engine at idle, driver stamps the throttle, engine revs up hard "
                  "and the light tracks start clattering as it pulls away, " + DRY,
    "MediumGas2": "a WW2 German Maybach V12 petrol tank engine at idle, throttle opened, deep throaty rev up with "
                  "exhaust burble, steel tracks begin to grind as the tank moves off, " + DRY,
    "SovietMediumGas": "a WW2 Soviet V-2 diesel tank engine at idle, throttle opened, a rough clattering diesel "
                       "roar builds with a puff of exhaust, tracks start squeaking as it moves off, " + DRY,
    "HeavyGas": "a huge WW2 heavy tank diesel engine at idle, throttle pushed, slow heavy low rumble rev up, "
                "massive steel tracks creak and grind as it starts rolling, " + DRY,
}
SECONDS = {"LightGas": 2.5, "GasMedium3": 2.5, "MediumGas2": 3.0, "SovietMediumGas": 3.0, "HeavyGas": 3.5}

def key():
    from dotenv import load_dotenv
    load_dotenv(os.path.join(ROOT, ".env.local"))
    k = os.environ.get("ELEVENLABS_API_KEY")
    if not k:
        raise SystemExit("No ElevenLabs key")
    return k

def main():
    takes = int(sys.argv[1]) if len(sys.argv) > 1 else 2
    from elevenlabs import ElevenLabs
    c = ElevenLabs(api_key=key())
    os.makedirs(OUT, exist_ok=True)
    for name, prompt in PROMPTS.items():
        for t in range(1, takes + 1):
            path = os.path.join(OUT, "%s_t%d.wav" % (name, t))
            if os.path.exists(path):
                continue
            audio = c.text_to_sound_effects.convert(text=prompt, duration_seconds=SECONDS[name], prompt_influence=0.6,
                                                    model_id="eleven_text_to_sound_v2", output_format="wav_44100")
            with open(path, "wb") as h:
                for chunk in audio:
                    h.write(chunk)
            print("wrote", path, flush=True)

if __name__ == "__main__":
    main()
