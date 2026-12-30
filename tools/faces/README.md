# Play the face on your computer

The real program of the face, played from a small script. The films in this repository were made with it.

```bash
g++ -std=c++17 -O2 -I../../android-app/app/src/main/cpp/rowlet_face -o story story.cpp
printf '0 mood idle\n1300 mood listen\n3900 mood think\n4700 gauge t AC 24 0.57 -1 2700\n5300 mood speak\n8000 end\n' > hot.txt
python3 sheet.py hot.txt 20 11 hot.png 280 8          # 20 pictures a second, 280 dots wide, 8 in a row
```

You need `g++`, and Python with numpy and Pillow.

| Line in the script | What it does |
|---|---|
| `0 mood idle` | from this millisecond on it waits. Also: `notice`, `listen`, `think`, `speak`, `learn`, `ring`, `muted`, `offline`, `asleep` |
| `7500 feel happy 1700` | a feeling for 1.7 seconds: `love`, `sad`, `proud`, `laugh`, `surprised`, `curious`, `confused`, … |
| `4700 gauge t AC 24 0.57 -1 2700` | the big number: temperature (`t`), loudness (`l`) or a word (`w`), its name, the value, how far along the scale, up or down, how long |
| `300 life fishing` | one of the 55 little scenes |
| `300 music 1` | music plays |
| `8000 end` | the end |

`story FRAMES_PER_SECOND SEED < script` writes the raw pictures: 768 × 384 grey dots each.
