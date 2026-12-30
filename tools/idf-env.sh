# Source this to get idf.py. ESP-IDF looks for a Python environment that matches the system's python3, so a system
# upgrade hides an installed one: put the environment that is there first on PATH.
for d in "$HOME"/.espressif/python_env/idf5.5_py3.*_env/bin; do
    [ -x "$d/python3" ] && PATH="$d:$PATH"
done
export PATH
source ~/esp/esp-idf/export.sh >/dev/null 2>&1
