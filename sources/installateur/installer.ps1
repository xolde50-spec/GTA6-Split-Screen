# GTA 6 Split Screen, créé par xolde : installe l'écran partagé dans Tequila 1.0.0 et dans Vodka Continued 1.1.5, ou l'enlève (-Desinstaller).
# Ce qui change : la bibliothèque du moteur natif (l'original est gardé à côté), et chez Tequila seulement, dans tequila.exe, l'empreinte de ce
# fichier (64 lettres), car Tequila remet sinon le sien à chaque lancement. La désinstallation remet tout exactement comme avant.
param([string]$Tequila, [string]$Vodka, [string]$Langue, [switch]$SansQuestion, [switch]$Desinstaller)
$ErrorActionPreference = 'Stop'
$ici = Split-Path -Parent $MyInvocation.MyCommand.Path
$zip = Split-Path -Parent $ici
$exeSha = 'A66959132CED9B140AC7FB92A4D37578949227238C0CB5080751B906BED7DD1A'  # tequila.exe de Tequila 1.0.0
$dllB3 = '8d52005acd83a0df11e69e2baf5161067612dcec7be42255b6b71b182e75e3c9'   # sa bibliothèque, comme tequila.exe la connaît (BLAKE3)
$enFr = $(if ($Langue) { $Langue } else { (Get-UICulture).TwoLetterISOLanguageName }) -eq 'fr'
function L($fr, $en) { if ($enFr) { $fr } else { $en } }
function Dire($t, $c = 'Gray') { Write-Host "  $t" -ForegroundColor $c }
function Fin($t) { Write-Host ''; Dire $t 'Red'; exit 1 }
function Fichier($p) { [IO.File]::Exists($p) }
function Sha($p) { (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash }
function Oui($q) { $SansQuestion -or (Read-Host "  $q $(L '(O/N, Entrée = oui)' '(Y/N, Enter = yes)')").Trim() -notmatch '^[nN]' }
function EstTequila($d) { $d -and (Fichier (Join-Path $d 'tequila.exe')) -and (Fichier (Join-Path $d 'tequila-launcher.exe')) }
function EstVodka($d) { $d -and (Fichier (Join-Path $d 'vodka-continued.exe')) -and (Fichier (Join-Path $d 'native\vodka-native.exe')) }

Write-Host ''
Dire '=============================================' 'Magenta'
Dire (L ' GTA 6 Split Screen : à deux sur un PC' ' GTA 6 Split Screen: two players, one PC') 'White'
Dire (L ' créé par xolde' ' made by xolde') 'White'
Dire '=============================================' 'Magenta'
Write-Host ''

while (@(Get-Process -Name 'tequila', 'tequila-native', 'game_scarlett_master', 'vodka-continued', 'vodka-native', 'hustler', 'larp' -ErrorAction SilentlyContinue).Count) {
    if ($SansQuestion) { Fin (L 'Le jeu est ouvert. Ferme-le et relance.' 'The game is open. Close it and start again.') }
    Dire (L 'Le jeu est ouvert. Ferme-le, puis appuie sur Entrée ici.' 'The game is open. Close it, then press Enter here.') 'Yellow'
    [void](Read-Host)
}

# ---- Où est le jeu ? Chaque lanceur l'a écrit ; sinon on demande.
function Reglages($nom) {
    $p = Join-Path $env:APPDATA "$nom\launcher-config.json"
    if (Fichier $p) { try { return [IO.File]::ReadAllText($p) | ConvertFrom-Json } catch { } }
}
function Dossier($reglages) {
    try { $x = $reglages.paths.larpExe; if ($x) { return [IO.Path]::GetDirectoryName($x) } } catch { }
}
$jeux = New-Object System.Collections.Generic.List[object]
function Ajouter($d) {
    if (-not $d) { return }
    $d = [IO.Path]::GetFullPath($d).TrimEnd('\')
    if ([IO.Path]::GetFileName($d) -ieq 'native') { $d = [IO.Path]::GetDirectoryName($d) }
    if (EstTequila $d) {
        $jeux.Add(@{ Nom = 'Tequila'; Version = '1.0.0'; Dossier = $d; Dll = 'tequila_native.dll'; Mods = (Join-Path $d 'mods')
                Sha = 'C691FB3A883B64655E2DCA88E5D277A3F96446F465F45575B7FC392E3E96EF1E' })
    } elseif (EstVodka $d) {
        $m = Join-Path $d 'mods'
        # (Un autre dossier de mods choisi dans le lanceur : il est lu en premier, et ViceHook y est peut-être déjà.)
        try { $autre = $vodkaReglages.paths.modsDir; if (-not $Vodka -and $autre -and (Fichier (Join-Path $autre 'ViceHook.dll'))) { $m = $autre } } catch { }
        $jeux.Add(@{ Nom = 'Vodka Continued'; Version = '1.1.5'; Dossier = $d; Dll = 'hustler_game.dll'; Mods = $m
                Sha = 'A5C9A5D6DA0EADD4B92D70322BEE0D1A4B3FCC80017F3ABB8E4D6309771FEBD2' })
    }
}
$vodkaReglages = Reglages 'app.skuza.vodka'
if ($Tequila -or $Vodka) { Ajouter $Tequila; Ajouter $Vodka }
else {
    Ajouter (Dossier (Reglages 'app.tequila.launcher'))
    Ajouter (Dossier $vodkaReglages)
}
if (-not $jeux.Count) {
    if ($SansQuestion) { Fin (L 'Ni Tequila ni Vodka Continued ne sont trouvés.' 'Neither Tequila nor Vodka Continued was found.') }
    Dire (L 'Choisis le dossier de ton jeu, celui où se trouve tequila.exe ou vodka-continued.exe.' 'Choose your game folder, the one with tequila.exe or vodka-continued.exe in it.') 'Yellow'
    Add-Type -AssemblyName System.Windows.Forms
    $b = New-Object System.Windows.Forms.FolderBrowserDialog
    $b.Description = (L 'Le dossier de ton jeu, celui où se trouve tequila.exe ou vodka-continued.exe' 'Your game folder, the one with tequila.exe or vodka-continued.exe in it')
    if ($b.ShowDialog() -ne 'OK') { Fin (L "Rien n'a été changé." 'Nothing was changed.') }
    Ajouter $b.SelectedPath
    if (-not $jeux.Count) { Fin (L "Ce n'est ni le dossier de Tequila, ni celui de Vodka Continued. Rien n'a été changé." 'This is neither the Tequila folder nor the Vodka Continued one. Nothing was changed.') }
}
if ($jeux.Count -gt 1 -and -not $SansQuestion -and -not $Desinstaller) {
    Dire (L "L'installer où ?" 'Install it where?') 'Yellow'
    for ($i = 0; $i -lt $jeux.Count; $i++) { Dire "  $($i + 1). $($jeux[$i].Nom)  ($($jeux[$i].Dossier))" 'White' }
    Dire "  $($jeux.Count + 1). $(L 'Les deux' 'Both')" 'White'
    $n = 0
    while (-not ([int]::TryParse((Read-Host (L "  Ton choix (1 à $($jeux.Count + 1))" "  Your choice (1 to $($jeux.Count + 1))")).Trim(), [ref]$n) -and $n -ge 1 -and $n -le $jeux.Count + 1)) { }
    if ($n -le $jeux.Count) { $jeux = @($jeux[$n - 1]) }
} else { foreach ($j in $jeux) { Dire "$(L "$($j.Nom) trouvé :" "$($j.Nom) found:") $($j.Dossier)" 'White' } }

# ---- tequila.exe : l'empreinte écrite après « tequila_native.dll ». Rien d'autre n'y change, jamais.
$lettres = [Text.Encoding]::GetEncoding(28591)
function Lire($exe) {
    $script:octets = [IO.File]::ReadAllBytes($exe)
    $m = [regex]::Matches($lettres.GetString($octets), 'tequila_native\.dll([0-9a-f]{64})')
    if ($m.Count -ne 1) { return $null }
    $script:place = $m[0].Groups[1].Index
    $m[0].Groups[1].Value
}
# Avec l'empreinte d'origine, est-ce bien le tequila.exe de la 1.0.0 ?
function EstLeBon {
    $b = [byte[]]$octets.Clone(); $lettres.GetBytes($dllB3).CopyTo($b, $place)
    $h = [Security.Cryptography.SHA256]::Create(); $r = [BitConverter]::ToString($h.ComputeHash($b)).Replace('-', ''); $h.Dispose()
    $r -eq $exeSha
}
function Ecrire($exe, $empreinte) {
    $lettres.GetBytes($empreinte).CopyTo($octets, $place)
    $neuf = "$exe.neuf"
    [IO.File]::WriteAllBytes($neuf, $octets)
    [IO.File]::Replace($neuf, $exe, [NullString]::Value)
}
function Poser($de, $vers) {
    Copy-Item -LiteralPath $de -Destination $vers -Force
    if ((Sha $de) -ne (Sha $vers)) { throw (L "$([IO.Path]::GetFileName($vers)) a été mal copié." "$([IO.Path]::GetFileName($vers)) was not copied well.") }
}
foreach ($j in $jeux) {
    $j.Chemin = Join-Path $j.Dossier "native\$($j.Dll)"; $j.Garde = "$($j.Chemin).original"
    $j.EstTequila = $j.Nom -eq 'Tequila'; $j.Exe = Join-Path $j.Dossier 'tequila.exe'
    if ($j.EstTequila) { $j.Est = Lire $j.Exe; $j.Bon = [bool]($j.Est -and (EstLeBon)) }
    $j.Origine = (Fichier $j.Chemin) -and (Sha $j.Chemin) -eq $j.Sha
    if (-not $j.EstTequila) { $j.V = ''; try { $j.V = [Diagnostics.FileVersionInfo]::GetVersionInfo((Join-Path $j.Dossier 'vodka-continued-launcher.exe')).ProductVersion } catch { }; $j.Bon = $j.V -eq $j.Version }
    $j.Gardee = (Fichier $j.Garde) -and (Sha $j.Garde) -eq $j.Sha
}
$liste = Join-Path $ici 'empreintes.txt'; $attendu = @{}
if (Fichier $liste) { foreach ($l in [IO.File]::ReadAllLines($liste)) { if ($l -match '^([\w.]+)=([0-9a-fA-F]{64})$') { $attendu[$Matches[1]] = $Matches[2] } } }

if ($Desinstaller) {
    # (Un double-clic suffit : rien à répondre, et seulement là où le mod est posé.)
    $poses = @($jeux | Where-Object { $_.Gardee -or ($_.EstTequila -and $_.Bon -and $_.Est -ne $dllB3) -or (Fichier (Join-Path $_.Mods 'EcranPartage.asi')) })
    if (-not $poses.Count) { Write-Host ''; Dire (L "L'écran partagé n'est pas installé : rien à enlever." 'The split screen is not installed: nothing to remove.') 'Green'; exit 0 }
    $jeux = $poses
    foreach ($j in $jeux) {
        try {
            if ($j.EstTequila) {
                # (tequila.exe d'abord : avec son empreinte d'origine, il remet lui-même son fichier s'il manque.)
                if ($j.Bon -and $j.Est -ne $dllB3) { [void](Lire $j.Exe); Ecrire $j.Exe $dllB3; if ((Sha $j.Exe) -ne $exeSha) { throw 'tequila.exe' } }
                if ($j.Gardee -and $j.Bon) { Copy-Item -LiteralPath $j.Garde -Destination $j.Chemin -Force }
            } elseif ($j.Gardee -and $j.Bon) {
                # (Une autre version : Vodka Continued a été mis à jour depuis et a déjà remis le sien, on n'y touche pas.)
                Poser $j.Garde $j.Chemin
            }
            if (Fichier $j.Garde) { [IO.File]::Delete($j.Garde) }
            foreach ($d in $j.Mods, (Join-Path $j.Mods 'disabled'), (Join-Path $j.Mods '.disabled')) {
                foreach ($f in 'EcranPartage.asi', 'EcranPartage.asi.disabled', 'EcranPartage.asi.off', 'EcranPartage.ini') { $p = Join-Path $d $f; if (Fichier $p) { [IO.File]::Delete($p) } }
            }
        } catch { Fin (L "La désinstallation a échoué dans $($j.Nom) : $($_.Exception.Message) Vérifie que le jeu est fermé, puis relance." "The removal failed in $($j.Nom): $($_.Exception.Message) Check that the game is closed, then start again.") }
        Write-Host ''
        Dire (L "L'écran partagé est enlevé. $($j.Nom) est comme avant. Tes autres mods et ViceHook sont toujours là." "The split screen is removed. $($j.Nom) is as it was. Your other mods and ViceHook are still there.") 'Green'
    }
    exit 0
}

# ---- Installation : tout est vérifié avant de changer quoi que ce soit.
$notreAsi = Join-Path $zip 'mods\EcranPartage.asi'; $notreHook = Join-Path $ici 'ViceHook\ViceHook.dll'
foreach ($f in @($notreAsi, $notreHook, $liste) + @($jeux | ForEach-Object { Join-Path $ici $_.Dll })) {
    if (-not (Fichier $f)) { Fin (L "Il manque $([IO.Path]::GetFileName($f)). Extrais tout le zip, puis relance. Si c'est déjà fait, ton antivirus a peut-être retiré ce fichier." "$([IO.Path]::GetFileName($f)) is missing. Extract the whole zip, then start again. If you already did, your antivirus may have removed this file.") }
}
$prets = @()
foreach ($j in $jeux) {
    $non = $null
    if ((Sha (Join-Path $ici $j.Dll)) -ne $attendu[$j.Dll] -or -not $attendu['blake3']) { Fin (L 'Un fichier du zip est abîmé. Télécharge-le à nouveau.' 'A file of the zip is damaged. Download it again.') }
    # (Déjà le nôtre, d'une version ou d'une autre, si l'original est gardé à côté.)
    if ($j.EstTequila) {
        if (-not $j.Bon) { $non = L "ce mod ne marche qu'avec Tequila 1.0.0, et le tien est une autre version." 'this mod only works with Tequila 1.0.0, and yours is another version.' }
        elseif (-not (Fichier $j.Chemin)) { $non = L "lance d'abord le jeu une fois avec Tequila (moteur Native), puis relance Installer.bat." 'first start the game once with Tequila (Native engine), then run Installer.bat again.' }
        elseif (-not $j.Origine -and -not $j.Gardee) { $non = L "native\tequila_native.dll n'est pas celui de Tequila 1.0.0. Lance le jeu une fois, puis relance Installer.bat." 'native\tequila_native.dll is not the one of Tequila 1.0.0. Start the game once, then run Installer.bat again.' }
    } else {
        if (-not $j.Bon -or (-not $j.Origine -and -not $j.Gardee)) { $non = L "ce mod ne marche qu'avec Vodka Continued 1.1.5 (version trouvée : $($j.V))." "this mod only works with Vodka Continued 1.1.5 (version found: $($j.V))." }
    }
    if ($non) { Dire "$($j.Nom) : $non" 'Red' } else { $prets += $j }
}
if (-not $prets.Count) { Fin (L "Rien n'a été changé." 'Nothing was changed.') }

Write-Host ''
Dire (L 'Ce mod ne fait pas que copier un fichier dans « mods ». Il change aussi :' 'This mod does more than copy a file into "mods". It also changes:') 'Yellow'
foreach ($j in $prets) {
    Dire (L "  - $($j.Nom) : native\$($j.Dll) est remplacé (l'original est gardé à côté)." "  - $($j.Nom): native\$($j.Dll) is replaced (the original is kept next to it).")
    if ($j.EstTequila) { Dire (L '  - dans tequila.exe, une ligne de 64 lettres est changée pour que Tequila accepte ce fichier.' '  - in tequila.exe, one line of 64 letters is changed so that Tequila accepts that file.') }
}
Dire (L "Desinstaller.bat remet tout comme avant. Ce n'est plus un Tequila ou un Vodka Continued officiel : en cas de souci, désinstalle avant de demander de l'aide à ses auteurs." 'Desinstaller.bat puts everything back. This is no longer an official Tequila or Vodka Continued: if something goes wrong, uninstall before asking its authors for help.')
Write-Host ''
if (-not (Oui (L 'Installer ?' 'Install?'))) { Fin (L "Rien n'a été changé." 'Nothing was changed.') }

foreach ($j in $prets) {
    try {
        [void][IO.Directory]::CreateDirectory($j.Mods)
        # ViceHook : mis s'il manque, mis à jour s'il est plus vieux que celui testé, jamais remplacé par un plus ancien.
        $leur = Join-Path $j.Mods 'ViceHook.dll'
        if (Fichier $leur) {
            $v = [Diagnostics.FileVersionInfo]::GetVersionInfo($leur); $n = [Diagnostics.FileVersionInfo]::GetVersionInfo($notreHook)
            $a = New-Object Version $v.FileMajorPart, $v.FileMinorPart, $v.FileBuildPart; $c = New-Object Version $n.FileMajorPart, $n.FileMinorPart, $n.FileBuildPart
            if ($a -lt $c) {
                if (-not (Oui (L "Le ViceHook de $($j.Nom) ($a) est trop vieux pour ce mod. Le passer en $c ? L'ancien sera gardé" "The ViceHook of $($j.Nom) ($a) is too old for this mod. Update it to $c? The old one will be kept"))) { Dire (L "$($j.Nom) : rien n'a été changé." "$($j.Nom): nothing was changed.") 'Red'; continue }
                Copy-Item -LiteralPath $leur -Destination "$leur.ancien" -Force
                Poser $notreHook $leur
            }
        } else { Poser $notreHook $leur }
        # (Le fichier avant tequila.exe : coupé entre les deux, Tequila remet simplement le sien.)
        if ($j.Origine) { Poser $j.Chemin $j.Garde }
        Poser (Join-Path $ici $j.Dll) $j.Chemin
        if ($j.EstTequila -and $j.Est -ne $attendu['blake3']) { [void](Lire $j.Exe); Ecrire $j.Exe $attendu['blake3']; if ((Lire $j.Exe) -ne $attendu['blake3'] -or -not (EstLeBon)) { throw 'tequila.exe' } }
        Poser $notreAsi (Join-Path $j.Mods 'EcranPartage.asi')
        foreach ($f in 'disabled\EcranPartage.asi', '.disabled\EcranPartage.asi', 'EcranPartage.asi.disabled', 'EcranPartage.asi.off') { $v = Join-Path $j.Mods $f; if (Fichier $v) { [IO.File]::Delete($v) } }
    } catch { Fin (L "L'installation a échoué dans $($j.Nom) : $($_.Exception.Message) Vérifie que le jeu est fermé et que ton antivirus n'a rien bloqué, puis lance Desinstaller.bat et recommence." "The installation failed in $($j.Nom): $($_.Exception.Message) Check that the game is closed and that your antivirus blocked nothing, then run Desinstaller.bat and start again.") }
    Write-Host ''
    Dire (L "C'est installé dans $($j.Nom) !" "Installed in $($j.Nom)!") 'Green'
    if (-not $j.EstTequila) {
        Dire (L 'Le premier lancement prépare le jeu à nouveau : compte environ 10 minutes, une seule fois.' 'The first start prepares the game again: allow about 10 minutes, only once.') 'White'
        $r = ''; try { $r = $vodkaReglages.launch.renderer } catch { }
        if ($r -and $r -ne 'native') { Dire (L 'Dans Vodka Continued, choisis Settings → Graphics → Renderer → Native : le mod ne marche pas avec Legacy.' 'In Vodka Continued, choose Settings → Graphics → Renderer → Native: the mod does not work with Legacy.') 'Yellow' }
    }
}
Write-Host ''
Dire (L 'Lance le jeu comme d''habitude. En ville, le joueur 2 appuie sur Start.' 'Start the game as usual. In the city, player 2 presses Start.') 'White'
Dire (L 'Jeu libre uniquement : pas de missions à deux pour l''instant.' 'Free roam only: no missions with two players for now.') 'White'
Dire (L 'Pour jouer seul : désactive « EcranPartage » dans la page Mods du lanceur, ou lance Desinstaller.bat.' 'To play alone: turn "EcranPartage" off in the Mods page of the launcher, or run Desinstaller.bat.') 'White'
exit 0
