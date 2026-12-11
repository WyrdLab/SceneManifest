# Scene Manifest Plugin

Bidirectional scene export/import for Unreal Engine 5. Export scene objects to JSON, import JSON to spawn actors. A lightweight alternative to USD for simpler workflows.

![Demo](./ExternalAssets/images/splash.gif)

## Status: no releases yet

There are no releases. A consumer pins a commit (a submodule pin, or a checked-out commit id) and moves the pin on
purpose: anything can change from one commit to the next, names, layouts and file formats included.

## Clone

```bash
git lfs install                  # once per machine: this repo keeps its binary files in Git LFS
git clone <repo URL> SceneManifest
cd SceneManifest
git lfs pull
```

## When to Use

**Use Scene Manifest** for simple placement data, level streaming prep, or external tool integration.

**Use USD** when you need full hierarchy, variants, references, and DCC round-tripping.

## Editor Integration

### Toolbar Button
A **Scene Manifest** button appears in the Level Editor toolbar (next to Platforms). Click to open the export/import dialog with:
- **Config picker** - Select a `USceneManifestConfig` DataAsset (optional)
- **Export All** - Export all actors in the level
- **Export Selected** - Export only selected actors
- **Import** - Import actors from a manifest file

### Window Menu
**Window → Scene Manifest** opens the same dialog.

## Key Concepts

- **Component-Centric Export**: Exports each `StaticMeshComponent` as its own entry using world transforms. A Blueprint with 3 meshes → 3 JSON entries.
- **Self-Describing Files**: JSON embeds coordinate system metadata for portable round-trips.
- **Two Entry Types**: `StaticMesh` (visual geometry) and `TargetActor` (transform markers for post-import workflows).

## Quick Start

### Using the Editor UI (Recommended)
1. Click **Scene Manifest** in the toolbar
2. Optionally select a config asset
3. Click **Export All**, **Export Selected**, or **Import**

### Using Blueprints/C++

```cpp
// From Editor Utility or Blueprint
USceneManifestLibrary::ExportSelectedToManifest(nullptr, "");  // Opens save dialog
USceneManifestLibrary::ExportAllToManifest(nullptr, "");       // Export entire level
USceneManifestLibrary::ImportFromManifest(nullptr, "");        // Opens file dialog
```

### With Config DataAsset

1. Right-click Content Browser → **Miscellaneous → Data Asset** → **SceneManifestConfig**
2. Configure coordinate system, naming, filtering
3. Either:
   - Right-click the config → **Open Scene Manifest**, or
   - Pass config to export/import functions programmatically

## JSON Format

```json
{
	"Manifest":
	{
		"Version": "2.0",
		"CoordinateSystem": "LH_ZUp",
		"Units": "Meters",
		"AdditionalScale": 1,
		"Offset":
		{
			"X": 0,
			"Y": 0,
			"Z": 0
		}
	},
	"Entries": [
		{
			"EntryType": "StaticMesh",
			"Name": "Wall_StaticMeshComponent0",
			"ActorClass": "/Script/Engine.StaticMeshActor",
			"SourceActorClass": "/Script/Engine.StaticMeshActor",
			"SourceActorName": "Wall",
			"SourceComponentName": "StaticMeshComponent0",
			"Tags": [],
			"Location":
			{
				"X": 1.5,
				"Y": 2,
				"Z": 0
			},
			"Rotation":
			{
				"Pitch": 0,
				"Yaw": 45,
				"Roll": 0
			},
			"Scale":
			{
				"X": 1,
				"Y": 1,
				"Z": 1
			},
			"MeshPath": "/Game/Meshes/SM_Wall.SM_Wall",
			"MaterialPaths": [
				"/Game/Materials/M_Brick.M_Brick"
			]
		},
		{
			"EntryType": "TargetActor",
			"Name": "SpawnPoint_01",
			"ActorClass": "/Script/Engine.TargetPoint",
			"Tags": [
				"SpawnPoint",
				"Team_A"
			],
			"Location":
			{
				"X": 0,
				"Y": 0,
				"Z": 1
			},
			"Rotation":
			{
				"Pitch": 0,
				"Yaw": 0,
				"Roll": 0
			},
			"Scale":
			{
				"X": 1,
				"Y": 1,
				"Z": 1
			}
		}
	]
}
```

The writer lays it out like this: the engine's JSON writer, tab-indented, each line ended by `\n`. Locations, rotations
and `Offset` are rounded to 4 decimals, scales and `AdditionalScale` to 6; a NaN or an infinity is written as `null`.
The importer skips an entry holding one, and refuses a file whose `Manifest` holds one in `AdditionalScale` or
`Offset`; a `null` `Version`, `CoordinateSystem` or `Units` just reads as its default. The parser reads any layout.

## Coordinate Systems

| Value | Description | Used By |
|-------|-------------|---------|
| `LH_ZUp` | Left-handed, Z-up | UE |
| `LH_YUp` | Left-handed, Y-up: UE's (X, Y, Z) is (X, Z, -Y) | |
| `RH_YUp` | Right-handed, Y-up: UE's (X, Y, Z) is (X, Z, Y) | glTF, Maya |
| `RH_ZUp` | Right-handed, Z-up | 3ds Max, CAD, MCNP |

**Units**: `Centimeters` (UE default), `Meters`, `Millimeters`, `Inches`, `Feet`

**Rotations** are the UE rotation seen through the system's axis remap, written as UE's Euler angles applied on the
target's own axes: Roll about X, then Pitch about Y, then Yaw about Z (fixed axes), with UE's signs. A positive Pitch
turns +X toward +Z, a positive Yaw turns +X toward +Y, and a positive Roll turns +Y toward -Z. No target tool's own
Euler order or signs are used, so rebuild the rotation from the angles with UE's matrix (`FRotationMatrix`), read on
the target's axes. With row vectors (`v' = v M`), and `sP`/`cP` the sine/cosine of Pitch (likewise Yaw and Roll):

```
M = | cP*cY                 cP*sY                  sP     |   <- where +X goes
    | sR*sP*cY - cR*sY      sR*sP*sY + cR*cY       -sR*cP |   <- where +Y goes
    | -(cR*sP*cY + sR*sY)   cY*sR - cR*sP*sY       cR*cP  |   <- where +Z goes
```

(Ref: `FRotationTranslationMatrix`, `Engine/Source/Runtime/Core/Public/Math/RotationTranslationMatrix.h`, UE 5.8.)
Files of `Version` 1.0 used other rotation rules, and (-X, Z, Y) for `RH_YUp`.

Import auto-detects from JSON metadata. Use `bForceCoordinateSettings` in config to override.

## Entry Types

### StaticMesh
Exports visual geometry. On import, spawns `AStaticMeshActor` with mesh and materials.

### TargetActor
Pure transform markers. Use for spline points, spawn locations, or reconstruction workflows that occur AFTER you load a scene. `ATargetPoint` actors export automatically; tag other actors with `ManifestTarget`.

**Post-import workflow:**
```cpp
TArray<AActor*> SpawnPoints;
UGameplayStatics::GetAllActorsWithTag(World, "SpawnPoint", SpawnPoints);
for (AActor* Marker : SpawnPoints) {
    // Spawn your gameplay actor at marker location
}
```

## Config Options

| Category | Options |
|----------|---------|
| **Coordinates** | System, Units, AdditionalScale, Offset |
| **Fields** | Toggle: Name, ActorClass, Tags, Location, Rotation, Scale, MeshPath, MaterialPaths |
| **Naming** | ActorName, ActorLabel, SequentialNumbered, ActorNameDeduped |
| **Filtering** | IncludeOnlyClasses, ExcludeClasses, RequireTags, ExcludeTags |
| **Import** | bReplaceExisting, TargetActorSpawnClass |

**Replace import** (`bReplaceExisting`): each entry's new actor replaces the existing actors whose label is exactly the
entry's `Name` (case counts) and whose class is exactly the one that entry spawns: `AStaticMeshActor` for a
`StaticMesh` entry; `TargetActorSpawnClass`, or `ATargetPoint` when unset, for a `TargetActor` entry. A subclass (a
Blueprint of either) or any other class is never deleted, and the old actors go only once the new one has spawned.
| **Custom Fields** | Extract from properties, tags, or constants |

## API Reference

### Export
| Function | Description |
|----------|-------------|
| `ExportAllToManifest(Config, Path)` | Export entire level |
| `ExportSelectedToManifest(Config, Path)` | Export selected actors |
| `ExportActorsToManifest(Config, Actors, Path)` | Export specific actors |
| `BuildManifestEntries(Config, Actors)` | Get entries without file write |

### Import
| Function | Description |
|----------|-------------|
| `ImportFromManifest(Config, Path)` | Import from file |
| `SpawnFromEntries(Config, Entries)` | Spawn from parsed entries |
| `ParseManifestJson(JsonString, OutMessages)` | Parse without spawning; a line per entry skipped |
| `ParseManifestMetadata(JsonString)` | Extract coordinate metadata |

## Auto-Excluded Actors

WorldSettings, Volumes, Brushes, Lights, Cameras, PlayerStart, Navigation, Sky/Fog actors are automatically skipped.
- To exclude something, simply add a matching exclude tag (see your data asset) - e.g., `ExcludeMe`

## Installation

1. Copy `SceneManifest` folder to `YourProject/Plugins/`
2. Regenerate project files
3. Enable in Edit → Plugins if needed
