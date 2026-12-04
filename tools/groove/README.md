# The groove table

`Source/GrooveTable.h` is made from the Groove MIDI Dataset (Google LLC, CC BY 4.0,
https://magenta.tensorflow.org/datasets/groove), MIDI only:

    curl -O https://storage.googleapis.com/magentadata/datasets/groove/groove-v1.0.0-midionly.zip
    unzip groove-v1.0.0-midionly.zip -d gmd
    pip install mido numpy
    python3 frames.py gmd/groove frames.json      # each 4/4 groove as a frame
    python3 table.py frames.json 42 table.json    # 42 groups, one performance from each, and the MPC's swing, in order
    python3 header.py table.json ../../Source/GrooveTable.h

See DECISIONS.md 816 for what each step does and why.
