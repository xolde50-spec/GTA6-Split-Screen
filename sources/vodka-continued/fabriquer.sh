#!/bin/bash
# Fabrique notre moteur natif de Vodka Continued 1.1.5. Résultat dans C:\Users\TOI\VodkaEssai\compil ; n'installe rien.
set -e
export PATH="$HOME/.cargo/bin:$PATH"
cd "${VODKA:-$HOME/VodkaEssai/port}/native"
export CARGO_TARGET_DIR='C:\Users\TOI\VodkaEssai\compil' CARGO_PROFILE_RELEASE_LTO=${LTO:-thin}
export DXC=${DXC:-'C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\dxc.exe'}
export CARGO_ENCODED_RUSTFLAGS="--remap-path-prefix=$(cygpath -w "$HOME")=."$'\x1f''-Clink-arg=/PDBALTPATH:%_PDB%'  # sans le nom du compte dans le fichier
cargo build --release --locked -p hustler-game --target x86_64-pc-windows-msvc
# Les morceaux en C gardent le chemin du dossier : même longueur, sans le nom du compte.
python -I - "$(cygpath -m /c/Users/TOI/VodkaEssai/compil/x86_64-pc-windows-msvc/release/hustler_game.dll)" "$(basename "$HOME")" <<'PY'
import os,re,sys
p,nom=sys.argv[1:]; b=open(p,'rb').read(); autre=(b'TOI'+b'_'*64)[:len(nom)]
b,n=re.subn(rb'(?i)([\\/]Users[\\/])'+re.escape(nom.encode()),lambda m:m[1]+autre,b)
os.replace(p,p+'.brut'); open(p,'wb').write(b); print(n,'chemins sans le nom du compte ; reste',b.count(nom.encode()))
PY
