# Library metadata reference

## `library.properties` fields

```properties
name=MySensor
version=1.2.0
author=Jane Doe <jane@example.com>
maintainer=Jane Doe <jane@example.com>
sentence=Reads temperature and humidity from the ACME-42 sensor.
paragraph=Handles I2C bring-up, calibration, and oversampling for the ACME-42.
category=Sensors
url=https://github.com/janedoe/MySensor
architectures=*
includes=MySensor.h
depends=Wire, Adafruit BusIO
```

- `architectures=*` means "any core"; otherwise a comma list (`avr,esp32`)
  restricts which targets the Library Manager offers it for.
- `includes` names the header the IDE auto-inserts when adding the library
  from the menu — optional, but worth setting to the primary umbrella header
  if the library ships several.
- `depends` — exact `name` values, comma-separated, no version constraint.

## `library.json` fields (PlatformIO)

```json
{
  "name": "MySensor",
  "version": "1.2.0",
  "description": "Reads temperature and humidity from the ACME-42 sensor.",
  "keywords": ["sensor", "i2c", "temperature"],
  "authors": [{ "name": "Jane Doe", "email": "jane@example.com" }],
  "repository": { "type": "git", "url": "https://github.com/janedoe/MySensor.git" },
  "license": "MIT",
  "frameworks": "arduino",
  "platforms": ["atmelavr", "espressif32", "raspberrypi"],
  "dependencies": [
    { "name": "Wire", "version": "*" },
    { "name": "adafruit/Adafruit BusIO", "version": "^1.14.0" }
  ]
}
```

`dependencies` accepts the same version-range and source forms as a
project's `lib_deps` (see `arduino-toolchain`'s `config-reference.md`) —
registry name with a semver range, a pinned version, or a Git/local source.

## `keywords.txt`

```
MySensor	KEYWORD1
begin	KEYWORD2
readTemperature	KEYWORD2
readHumidity	KEYWORD2
CalibrationData	KEYWORD3
MYSENSOR_ADDR_DEFAULT	LITERAL1
```

Fields are tab-separated (not space-separated — a space-aligned file parses
but highlights nothing). `KEYWORD1` colors classes/datatypes, `KEYWORD2`
methods/functions, `KEYWORD3` structures, `LITERAL1` constants. Purely
cosmetic for the IDE and Library Manager listing — never a compile error
either way.

## `examples/` layout

```
examples/
  Basic/
    Basic.ino
  Calibration/
    Calibration.ino
```

The IDE's File → Examples submenu is built by scanning `examples/*/` for a
`.ino` file matching its parent folder's name exactly — `Basic/Basic.ino`,
not `Basic/basic_example.ino`. A mismatch doesn't error; the example just
never appears in that menu.
