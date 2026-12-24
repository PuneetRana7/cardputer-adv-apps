# dictaphone-pull

Host-side helpers for `apps/dictaphone`: get the WAV files off the device and, as an example, transcribe and sort them. Python 3, standard library only.

## 1. Get the recordings

```sh
# from the microSD card mounted on this computer
python3 pull.py --card /Volumes/SDCARD --dest recordings

# or over Wi-Fi: on the device press w, join the shown network (dictaphone-xxxx) with the shown password, then
python3 pull.py --wifi --dest recordings
```

Existing files with the same size are skipped, nothing is deleted on the device. Over Wi-Fi the device serves `/files` (`name size` per line) and `/f?n=<name>`.

## 2. Example: transcribe with whisper.cpp and sort into task / idea / trash

Prerequisite: [whisper.cpp](https://github.com/ggml-org/whisper.cpp) built (`whisper-cli`) and a model downloaded (`models/download-ggml-model.sh base`). The recordings are already 16 kHz mono 16-bit WAV, which is what whisper.cpp wants.

```sh
python3 transcribe_sort.py recordings --model ~/whisper.cpp/models/ggml-base.bin --out sorted
```

Result:

```
sorted/task/20261013_142530.wav + .txt
sorted/idea/...
sorted/trash/...
sorted/index.csv         file,label,text
```

The sorting is keyword based (`rules.example.json`: `task`, `idea` lists, `min_words`, `ignore_patterns`); task wins over idea, short or blank clips go to trash. Copy the rules file and pass it with `--rules` to adapt it to your language and habits. Nothing leaves your machine.

Tests of the classifier: `python3 -m unittest test_transcribe_sort`.
