"""Crushable prop sounds, step 1: fetch raw takes from the ElevenLabs text-to-sound-effects service.

Usage: python ku_crush_sounds_generate.py [--only Group[,Group]] [--max-total 40]

Writes Saved/SkirmishMaps/Kursk/agents/sound/raw/<Group>_<nn>.mp3 and appends every paid request to raw/ledger.json.
A take that exists is never requested again, and the run stops at --max-total requests in the ledger.
The key is read at run time from the project's .env.local (ELEVENLABS_API_KEY) and never printed. Prompts are plain sound
descriptions. Next step: ku_crush_sounds_build.py.
"""
import argparse
import json
import os

PROJECT = 'D:/UE5Projects/RTS_Survival/'
RAW = PROJECT + 'Saved/SkirmishMaps/Kursk/agents/sound/raw/'
LEDGER = RAW + 'ledger.json'
DRY = 'single event, starts immediately, dry close recording, no reverb, no music, no voice, no engine'

LOUD = 'starts immediately, dry close recording, no reverb, no music, no voice, no engine'

# group -> (seconds, [prompts]); the take number is the position in the list, so only append
TAKES = {
    'DryGrass': (1.0, [
        f'dry dead grass and brittle thistle stalks flattened under a heavy weight, short soft crisp crunch, {DRY}',
        f'a handful of dry straw and dead weeds crushed underfoot, short crackly rustle, {DRY}',
        f'brittle dry thistle stems snapping softly as they are pressed flat, short, {DRY}',
        f'dry steppe grass pressed down quickly, short swish and light crackle, {DRY}',
        f'dry hay squashed once, short crisp crunch with fine crackle, {DRY}',
        f'loud crisp crunch of dry grass and dead leaves stomped flat, short and dense, {LOUD}',
    ]),
    'Wheat': (1.8, [
        f'heavy object pushing through a dense field of dry ripe wheat, stalks rustling and snapping, {DRY}',
        f'many dry wheat stalks bending, breaking and being pressed to the ground, long rustle with small snaps, {DRY}',
        f'dry reeds and straw being flattened by something wide and heavy, swishing rustle and brittle cracks, {DRY}',
        f'driving into standing dry corn and wheat, loud crisp rustle and stalk snaps, {DRY}',
        f'big bundle of dry straw crushed and dragged, rustling and crackling, {DRY}',
        f'loud thick crunch of dry straw and wheat stalks flattened by a wide roller, dense crackle and rustle, {LOUD}',
        f'loud crashing through tall dry reeds, dense stalks breaking and swishing, {LOUD}',
    ]),
    'Rock': (1.2, [
        f'small limestone boulder cracking apart under great pressure, sharp stone crack then gravel crumbling, {DRY}',
        f'a rock splits with one hard crack and a few stone fragments fall and grind, short, {DRY}',
        f'stones crushed under a heavy steel track, hard crack and gritty gravel crunch, short, {DRY}',
        f'brittle limestone block breaking, sharp snap, small pebbles scattering, short, {DRY}',
        f'fist sized rocks crushed in a press, stone crunch and grit, short, {DRY}',
        # second round: the first five were sparse clicks with nothing between them
        f'loud dense crunch of limestone rocks being crushed to gravel by a heavy machine, {LOUD}',
        f'large stone block shattering with a loud hard crack, followed at once by rubble and grit crumbling, {LOUD}',
        f'heavy boulder grinding and breaking on stone, loud gritty crunch, {LOUD}',
        f'loud rock smash, stone breaking into pieces, thick debris, {LOUD}',
    ]),
    'FenceWood': (1.2, [
        f'old dry wooden fence rail snapping, sharp wood crack and splinters, short, {DRY}',
        f'weathered wooden picket fence broken by a heavy weight, two quick cracks and boards clattering, short, {DRY}',
        f'woven stick fence crushed, many thin dry branches snapping quickly, short, {DRY}',
        f'thin dry wooden planks breaking and splintering, short brittle crunch, {DRY}',
        f'wooden fence post cracks and breaks off, splinters falling, short, {DRY}',
    ]),
    'Stump': (1.4, [
        f'thick burnt tree log splintering under a heavy weight, deep wood crack with charcoal crunching, short, {DRY}',
        f'charred tree trunk crushed, dull heavy crack then crumbly charcoal crunch, short, {DRY}',
        f'big dry log breaking in half, deep woody crack, bark and coal crumbling, short, {DRY}',
        f'burnt tree stump crushed flat, wood fibres tearing and splintering, charcoal crackle, short, {DRY}',
        f'heavy piece of charcoal and burnt timber crushed, low crunch and splinters, short, {DRY}',
    ]),
    'ScrapMetal': (1.3, [
        f'rusty sheet metal buckling and crumpling under a heavy weight, short crunch, {DRY}',
        f'empty steel oil drum crushed flat, metal buckling pop and crumple, short, {DRY}',
        f'old metal ammunition box crushed, thin steel crunch and rattle, short, {DRY}',
        f'rusted tin and scrap iron flattened by a heavy steel track, harsh metal crunch and creak, short, {DRY}',
        f'car body panel crushed quickly, dull metal crumple with a short scrape, {DRY}',
        f'loud crumple of a rusty steel barrel being flattened, metal buckling and creaking, {LOUD}',
        f'loud crunch of a corrugated iron sheet bent and crushed, rattling thin metal, {LOUD}',
    ]),
}


def load_key():
    from dotenv import dotenv_values
    key = os.environ.get('ELEVENLABS_API_KEY') or dotenv_values(PROJECT + '.env.local').get('ELEVENLABS_API_KEY')
    if not key:
        raise SystemExit('No ElevenLabs key in .env.local')
    return key


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--only', default='')
    parser.add_argument('--max-total', type=int, default=40)
    args = parser.parse_args()
    only = [g for g in args.only.split(',') if g]
    os.makedirs(RAW, exist_ok=True)
    ledger = json.load(open(LEDGER, encoding='utf-8')) if os.path.exists(LEDGER) else []
    from elevenlabs import ElevenLabs
    client = ElevenLabs(api_key=load_key())
    for group, (seconds, prompts) in TAKES.items():
        if only and group not in only:
            continue
        for index, prompt in enumerate(prompts, start=1):
            name = f'{group}_{index:02d}'
            path = RAW + name + '.mp3'
            if os.path.exists(path):
                continue
            if len(ledger) >= args.max_total:
                raise SystemExit(f'stopped: {len(ledger)} requests made, the limit is {args.max_total}')
            ledger.append(dict(name=name, seconds=seconds, prompt=prompt))
            with open(LEDGER, 'w', encoding='utf-8') as handle:
                json.dump(ledger, handle, indent=1)
            try:
                data = b''.join(client.text_to_sound_effects.convert(text=prompt, duration_seconds=seconds, prompt_influence=0.6))
            except Exception as error:  # noqa: BLE001 - never echo the request (it carries the key header)
                raise SystemExit(f'{name}: request failed, {type(error).__name__} status {getattr(error, "status_code", None)}')
            with open(path, 'wb') as handle:
                handle.write(data)
            print(name, len(data), 'bytes', flush=True)
    print('requests in ledger:', len(ledger))


if __name__ == '__main__':
    main()
