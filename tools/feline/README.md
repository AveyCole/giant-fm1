Run from the project root with Blender 4.3.2 and Python with NumPy. The first command regenerates the portrait blend, render and surface samples. The second replaces src/feline_bake.inc using those samples. The runtime builds lighter hair geometry for the headset.

    blender -b --python-exit-code 1 -P tools/feline/atelier.py
    python tools/feline/bake.py
