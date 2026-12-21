"""ElevenLabs takes for direction L (incoming artillery shell, recording-style). Raw wavs -> Saved/ShellWhistle/el_raw.
Key from ELEVENLABS_API_KEY or the project .env.local (never printed). Skips takes that already exist."""
import os, sys
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
OUT = os.path.join(ROOT, "Saved", "ShellWhistle", "el_raw")
NO = "no explosion, no impact, no music, no voices, no cartoon whistle tone"
PROMPTS = {
    "Rush": "a single WW2 howitzer shell incoming from high above, realistic field recording from a trench, a tearing "
            "rush of air that grows louder very fast as the shell falls toward the listener, " + NO,
    "Freight": "a heavy artillery shell falling out of the sky, deep rumbling freight-train roar of torn air building "
               "up over two seconds, dark and menacing, realistic documentary recording, " + NO,
}

def key():
    from dotenv import load_dotenv
    load_dotenv(os.path.join(ROOT, ".env.local"))
    k = os.environ.get("ELEVENLABS_API_KEY")
    if not k:
        raise SystemExit("No ElevenLabs key")
    return k

def main():
    takes = int(sys.argv[1]) if len(sys.argv) > 1 else 3
    from elevenlabs import ElevenLabs
    c = ElevenLabs(api_key=key())
    os.makedirs(OUT, exist_ok=True)
    for name, prompt in PROMPTS.items():
        for t in range(1, takes + 1):
            path = os.path.join(OUT, "%s_t%d.wav" % (name, t))
            if os.path.exists(path):
                continue
            audio = c.text_to_sound_effects.convert(text=prompt, duration_seconds=3.0, prompt_influence=0.6,
                                                    model_id="eleven_text_to_sound_v2", output_format="wav_44100")
            with open(path, "wb") as h:
                for chunk in audio:
                    h.write(chunk)
            print("wrote", path, flush=True)

if __name__ == "__main__":
    main()
