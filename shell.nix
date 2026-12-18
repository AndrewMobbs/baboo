# Used by both `nix develop` (flake.nix passes pkgs) and plain `nix-shell`,
# which falls back to the nixpkgs revision pinned in flake.lock.
{ pkgs ? let
    lock = (builtins.fromJSON (builtins.readFile ./flake.lock)).nodes.nixpkgs.locked;
  in import (fetchTarball {
    url = "https://github.com/NixOS/nixpkgs/archive/${lock.rev}.tar.gz";
    sha256 = lock.narHash;
  }) {}
}:

let
  # Windows cross toolchain: LLVM-MinGW (UCRT). Produces binaries that depend
  # only on system DLLs (the GCC MinGW toolchain drags in libmcfgthread-2.dll).
  # godot-cpp: scons platform=windows use_mingw=yes use_llvm=yes
  mingw = pkgsCross: pkgsCross.mingw-ucrt-x86_64-llvm.buildPackages;

  godot = pkgs.godot_4;
  exportTemplates = pkgs.godot_4-export-templates-bin;
  templateVersion = builtins.replaceStrings [ "-" ] [ "." ] godot.version; # e.g. 4.7.2.stable

  # Python used by asset-generation / build scripts.
  python = pkgs.python3.withPackages (ps: with ps; [
    pillow      # image generation / manipulation
    numpy
    scipy       # audio synthesis, filters
    mido        # write MIDI for music
    pyyaml
  ]);
in
pkgs.mkShell {
  packages = with pkgs; [
    # --- general ---
    git
    git-lfs
    uv
    python
    jq
    ripgrep
    xvfb-run           # offscreen rendering for automated capture

    # --- engine ---
    godot

    # --- C++ / GDExtension build (Linux native) ---
    scons
    pkg-config
    clang-tools        # clangd, clang-format, clang-tidy
    gdb
    valgrind
    ccache

    # --- Windows cross-build & testing ---
    (mingw pkgs.pkgsCross).clang
    (mingw pkgs.pkgsCross).llvm   # llvm-ar etc.
    wine64

    # --- 2D art ---
    imagemagick
    inkscape           # SVG authoring + headless rasterising
    krita
    libresprite        # pixel art (FOSS aseprite fork)
    oxipng             # lossless PNG optimisation

    # --- 3D ---
    blender            # also scriptable headless: blender -b -P script.py

    # --- audio ---
    sox
    ffmpeg
    sfxr               # retro SFX generator
    fluidsynth         # render MIDI -> wav
    soundfont-fluid
    lmms
    audacity

    # --- fonts ---
    fontforge
  ];

  SOUNDFONT = "${pkgs.soundfont-fluid}/share/soundfonts/FluidR3_GM2-2.sf2";
  GODOT_EXPORT_TEMPLATES = "${exportTemplates}/share/godot/export_templates/${templateVersion}";

  shellHook = ''
    # Godot looks for export templates in ~/.local/share/godot/export_templates/<version>.
    tpl_dir="''${XDG_DATA_HOME:-$HOME/.local/share}/godot/export_templates"
    # (Re)point the symlink if it's missing or stale (e.g. after a nix GC / version bump).
    if [ ! -e "$tpl_dir/${templateVersion}" ] || [ -L "$tpl_dir/${templateVersion}" ] \
       && [ "$(readlink "$tpl_dir/${templateVersion}")" != "$GODOT_EXPORT_TEMPLATES" ]; then
      mkdir -p "$tpl_dir"
      ln -sfn "$GODOT_EXPORT_TEMPLATES" "$tpl_dir/${templateVersion}"
      echo "Linked Godot export templates -> $tpl_dir/${templateVersion}"
    fi

    export CCACHE_DIR="$PWD/.ccache"
    echo "baboo dev shell: Godot ${godot.version}"
  '';
}
