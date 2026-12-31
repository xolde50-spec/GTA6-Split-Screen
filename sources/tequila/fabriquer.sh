#!/bin/bash
# Fabrique notre Tequila natif. Usage : outils/fabriquer.sh [nom]
# Résultat dans C:\Users\TOI\TequilaEssai\compil ; n'installe rien.
set -e
export PATH="$HOME/.cargo/bin:$PATH"
cd "$(dirname "$0")/../tequila/native"
export CARGO_TARGET_DIR='C:\Users\TOI\TequilaEssai\compil'
export CARGO_PROFILE_RELEASE_LTO=${LTO:-thin}
export CARGO_ENCODED_RUSTFLAGS=$'-C\x1ftarget-cpu=x86-64-v3\x1f'"--remap-path-prefix=$(cygpath -w "$HOME")=."  # sans le nom du compte dans le fichier
export TEQUILA_BUILD_ID="${1:-ecran-partage}"
for cible in "--bin tequila-native" "--lib"; do  # la DLL en dernier : les deux écrivent tequila_native.pdb
  cargo build --release --locked -p tequila-game $cible --target x86_64-pc-windows-msvc
done
ls -la /c/Users/TOI/TequilaEssai/compil/x86_64-pc-windows-msvc/release/*equila*.{dll,exe}
# Les morceaux en C gardent le chemin du dossier : même longueur, sans le nom du compte.
python -I - "$(cygpath -m /c/Users/TOI/TequilaEssai/compil/x86_64-pc-windows-msvc/release/tequila_native.dll)" "$(basename "$HOME")" <<'PY'
import os,re,sys
p,nom=sys.argv[1:]; b=open(p,'rb').read(); autre=(b'TOI'+b'_'*64)[:len(nom)]
b,n=re.subn(rb'(?i)([\\/]Users[\\/])'+re.escape(nom.encode()),lambda m:m[1]+autre,b)
os.replace(p,p+'.brut'); open(p,'wb').write(b); print(n,'chemins sans le nom du compte')
PY
