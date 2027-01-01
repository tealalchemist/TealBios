# ROM tools

From the repository root, activate the existing environment and install dependencies:

```sh
source venv/bin/activate
pip install -r requirements.txt
```

Extract a BIOS, generate an editable manifest, and rebuild it:

```sh
python tools/rom extract bios.bin
python tools/rom generate_manifest bios
python tools/rom pack bios/manifest.yml
cmp bios.bin bios/repacked.bin
```

Use `-o` / `--output` for an explicit destination, and `--force` to overwrite
existing output.

Extraction produces numbered files (ROM names can repeat), `metadata.json`, and
`tail.bin`. Keep these together. The manifest preserves directory order, raw names,
EXTINFO sizes, alignment padding, and image size. Source paths are relative to the
manifest. Edit an entry's `source` to substitute a module, then pack again.

Packing updates ROMDIR file sizes and lays files out sequentially at 16-byte
boundaries. Unchanged images round-trip exactly, including padding and trailing
data. Resized modules can move subsequent files; any embedded absolute addresses
remain your responsibility. Growth may consume leading FF bytes in the preserved
tail, but fails if it would overwrite other tail data or exceed the image size.
Keep ROMDIR and EXTINFO sources intact unless deliberately editing their metadata.

The tool uses Python 3 and PyYAML. It can also be invoked directly as `tools/rom`
with the virtual environment activated.

## Generated ROMVER

`src/romver/romver.yml` contains the version (quoted `"01.60"` format), region, and
console type (`C` for console, `D` for development). The generator supplies the
local build machine's current date and appends newline and NUL for a 16-byte file.

```sh
cmake --preset debug
cmake --build --preset debug --target romver
```

The presets select `venv/bin/python` explicitly; activation is unnecessary for
CMake. ROMVER is also included in the default build. Output is
`build/debug/iop/romver/ROMVER` (or the `release` directory), staged to
`build/debug/modules/ROMVER`. Every build
checks the date, but an unchanged result keeps its timestamp. Generated project
artifacts belong in `build/`.

To invoke the generator directly:

```sh
venv/bin/python tools/rom generate_romver src/romver/romver.yml \
  --output build/generated/ROMVER --force
```

## Generated IOP boot lists

`src/iop/iopbtconf/iopbtconf.yml` and `iopbtcon2.yml` define separate ordered boot lists:

```yaml
start_address: 0x800
modules:
  - SYSMEM
  - LOADCORE
  # Additional modules in load order
```

The generator emits the hexadecimal `@` address directive followed by one module
name per line, using ASCII and LF line endings with a final LF and no NUL.
The address directive specifies where the kernel's first module is placed; see
[ps2tek's IOPBOOT documentation](https://psi-rockin.github.io/ps2tek/#bios).

Both files are included in default CMake builds. Individual targets are available:

```sh
cmake --build --preset debug --target iopbtconf iopbtcon2
```

Outputs are `build/debug/iop/iop/iopbtconf/IOPBTCONF` and `IOPBTCON2` (or the
corresponding `release` directory), staged to `build/debug/modules/`. Only changed inputs trigger regeneration.
For direct generation:

```sh
venv/bin/python tools/rom generate_iopbtconf src/iop/iopbtconf/iopbtconf.yml \
  --output build/generated/IOPBTCONF --force
```

The current schema supports the address directive and module names. Include and
function-call directives are not supported.

## Staged project modules

Normal builds stage generated TealBios files under `build/<preset>/modules/`.
You can also run `cmake --build --preset debug --target modules` explicitly.
The tracked `res/manifest.yml` uses artifact filenames rather than build paths:

```yaml
rom:
  size: 4194304
  fill: 0xff
files:
  - name: RESET
    source: RESET.bin
  - name: ROMVER
    source: ROMVER
```

When an IRX module is implemented, its mapping can use `name: IGREETING` and
`source: IGREETING.irx`: extensions belong to artifacts, not ROMDIR names.
The packer emits ROMDIR and EXTINFO automatically for project manifests.
The optional `rom.serial` writes a build identifier to EXTINFO for emulator
BIOS listings. Without a serial, EXTINFO is empty.
An aligned per-file `offset` reserves space ahead of a ROM-linked payload.
The standalone manifest uses it for IOPBOOT.

```sh
venv/bin/python tools/rom pack res/manifest.yml \
  --module-dir build/debug/modules --output build/debug/TealBios.bin --force
# Or let CMake stage and pack everything:
cmake --build --preset debug --target rom_image
```

Project manifests require explicit `--module-dir` and `--output`. Relative source
filenames resolve under that module directory; absolute paths remain absolute.
CMake's staging helper is `tealbios_stage_module(filename source producer)` in
`cmake/StageModule.cmake`. Register new artifacts before creating the `modules`
target in the root CMakeLists.txt.

Existing extracted version-1 manifests still pack byte for byte without changes.
Their sources default to paths relative to the manifest, or to `--module-dir`
when supplied; their preserved tail remains relative to the manifest.

The standalone project manifest packs all modules used by the PS2 boot lists.

## Project site

`site/` holds the GitLab Pages site. CI publishes it on pushes to main and
after each release, reading the newest release's version and date from GitLab.
The compatibility table comes from `site/compat.yml`; its header lists the
allowed regions and statuses, and `test_site` checks every entry.
The page's text is in `site/text/<language>.yml`: each key fills the
placeholder of the same name in `site/index.html`. English is the page at the
top of the site and Japanese is under `ja/`. The build fails if a language's
keys differ from English's or a key has no placeholder. Compatibility notes
are written only in English.
The build adds a hash of each stylesheet, script and SVG to its links, so
browsers fetch a file again only after it changes. To preview it locally:

```sh
python3 tools/build_site.py --output build/site --version v00.25 --date 2026-12-17 \
  --project-url https://gitlab.com/tealalchemist/tealbios
```

CI also passes `--site-url https://tealbios.com`, which adds the canonical
link, link-preview tags, `robots.txt` and `sitemap.xml`. Local previews leave
it out.

Browsers don't run the cube's module script from a file, so serve it:

```sh
python3 -m http.server --directory build/site
```

Then open <http://localhost:8000>.

## Release notes

`release_notes.py` drafts the notes for the next tag from the commits since the
previous `v*` tag. A commit that bumps ROMVER is a fix, and the compatibility
changes in that commit are listed under it. Other compatibility changes are
grouped by their new status. Status drops are marked and warned about.
Edit the draft, then tag with it:

```sh
python3 tools/release_notes.py > build/notes.md
git tag -a v00.32 -F build/notes.md
```

CI uses the tag message as the release description.

## OSDSYS icons

`res/icons.json` holds the menu's small 3D icons, keyed by name. Each icon is
rows of `#` (a cube) and `.` (empty), all the same width, and a `depth` in
cubes. `tools/bake_icons.py` checks them and packs them into `OSDICONS`, which
the build places in the ROM. OSDSYS loads it at startup; if it is missing or
invalid, the plain cube stands in.
