# WiFi Sense - AI position model (record -> train -> upload)

The hub records, for every 0.2 s window, **120 features** (per link: 13 + 13 subcarrier-group changes, CSI/RSSI activity and RSSI,
for all 4 links, plus 4 "link valid" flags) together with a **label**: `0` empty room, `1` movement outside the zone,
`2+k` a person standing/shuffling on numbered spot `k`. A small neural network (MLP) learns the mapping and the hub runs it live.

## 1. Record (web UI -> AI tab)
1. Calibrate the empty room first (Settings).
2. AI -> choose the grid (5x5 = 25 spots, ~6 min per round) -> **Start guided recording**. It speaks the instructions.
   * *empty*: leave the area; *outside*: walk around outside the boards like people normally do; *spots*: shuffle slowly within ~40 cm of the spot.
3. Do **3 or more rounds**, ideally on different days / times. The newest round is held back as a fair test.
4. **Download dataset** (`wifisense-dataset.bin`). It lives in the hub's RAM - download before rebooting. Use *Clear dataset* only when starting over or changing the grid.

## 2. Train (PC)
```bash
pip install numpy
python train.py wifisense-dataset.bin -o model.bin          # several dataset files may be listed
```
It prints training and **validation** numbers (class accuracy, presence accuracy, in-zone mean / 90th-percentile error in metres,
false alarms on empty, outside-counted-as-person). **Only the validation numbers mean anything.** If they are poor, record more rounds
(more days, more variety), then train again. Training takes about a minute and needs no GPU.

## 3. Upload
AI tab -> choose `model.bin` -> **Upload model**, then tick *Use the AI model*. The model is stored on the hub (survives reboots).
It is tied to the room size - if you change width/depth, record and train again.

## Notes
* `sim_dataset.py` makes a **synthetic** dataset to test the tools (`python sim_dataset.py sim.bin 4`). Results on it say nothing about your room.
* Firmware and trainer are cross-checked: `tools/test_nn.cpp` (outputs agree to ~1e-7).
* Motion based: a person lying perfectly still is not seen - the hold time keeps them marked after the last movement.
