"""How long a line takes, when each of its words shows, and the silent sound that stands in until it is recorded."""
import re
import struct
import wave

# Seconds for the radio chain, plus seconds per English word; from the lines already in the game.
PACE = {"Advisor": (1.6, 0.33), "Kotthaus": (1.6, 0.34), "Magpie": (1.6, 0.36)}
# The portrait that stands in now, and the one still to be made.
PORTRAITS = {"Advisor": ("GermanAnnouncer", "GermanAnnouncer"), "Kotthaus": ("GermanScavengers", "GermanMechanic"),
             "Magpie": ("SovietSturmovikPilot", "SovietSpotter")}
PLAIN = {"ze": "the", "zis": "this", "zat": "that", "zey": "they", "zem": "them", "zeir": "their", "zere": "there", "zen": "then", "und": "and"}
FIRST, LAST, PAUSE = 0.7, 0.4, 0.35     # quiet before the first word, after the last one, and between sentences
BOX = 80                                # letters in the two lines of the subtitle box
RATE = 16000


def english(row):
    return row["definition"]["Subtitle"] if "definition" in row else row["subtitle"]


def audio(row):
    return row["definition"]["Audio"] if "definition" in row else row["audio"]


def estimate(row):
    base, word = PACE[row["speaker"]]
    return round(base + word * len(re.findall(r"[^\W_][\w'-]*", english(row))), 1)


def chunks(text):
    """Word lists that show together: one sentence each; a long one is cut at a comma when that leaves both parts short."""
    out = []
    for sentence in re.findall(r"[^.!?]+[.!?]+", text):
        words, start = sentence.split(), 0
        while len(" ".join(words[start:])) > BOX:
            fits = [i for i in range(start + 1, len(words)) if len(" ".join(words[start:i])) <= BOX]
            commas = [i for i in fits if words[i - 1].endswith((",", ":"))]
            cut = (commas or fits)[-1]
            out.append(words[start:cut])
            start = cut
        out.append(words[start:])
    return out


def sentences(row):
    """The Sentences of FCinematicTranscriptRow for a line that is row["seconds"] long."""
    parts = chunks(english(row))
    room = row["seconds"] - FIRST - LAST - PAUSE * (len(parts) - 1)
    per = room / sum(len(word) + 2 for part in parts for word in part)
    out, now = [], FIRST
    for part in parts:
        words = []
        for word in part:
            end = now + per * (len(word) + 2)
            words.append({"Text": word, "StartSeconds": round(now, 3), "EndSeconds": round(end, 3)})
            now = end
        out.append({"Words": words})
        now += PAUSE
    return out


def write_silence(path, seconds):
    count = round(seconds * RATE)
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(struct.pack("<h", 0) * count)
