# 2D Grid System {#grid_guide}

Gorgon provides a comprehensive, C++17 2D grid system built for games—tile maps, dungeon crawlers, strategy boards, cellular automata, heatmaps, fog-of-war layers, and image pixel manipulation.

> **Interactive Example:** Build and run **GridExplorer** (`Examples/Basics/Grid`) to experiment interactively with all 11 scenarios (basics & views, filtering, autotiling `NeighborMask`, flood fill, circles, FoV & ray casting, A* pathfinding & AP range, hex grids, heatmap/bool operators, sliding/gravity, morphology & pattern search, JSON & binary `.gor` serialization, and PNG export) alongside live, copyable C++ snippets.

---

## 1. Headers & Organization

Include the umbrella header for all core grid types, views, selections, algorithms, and operators:

```cpp
#include <Gorgon/Containers/Grid.h>
```

Optional modules are kept opt-in so regular builds stay lightweight:

| Header | Contents |
|---|---|
| `<Gorgon/Containers/Grid.h>` | `Grid`, `GridView`, `GridSelection`, `RowSelection`, `ColumnSelection`, `GridTraits`, iterators, algorithms, operators |
| `<Gorgon/Containers/Grid/JSON.h>` | Opt-in JSON serialization (`ToJSON`, `GridFromJSON`, `FromJSON`, `SaveJSON`, `LoadJSON`) |
| `<Gorgon/Resource/Grid.h>` | Type-erased binary `Resource::Grid` asset (auto-narrowing, VarInt, LZMA, late loading) |
| `<Gorgon/Resource/GridJSON.h>` | Opt-in bridge (`Resource::ImportJSON`, `Resource::ExportJSON`) |

---

## 2. Core Types & Ownership Model

### `Grid<T_, Traits_>` — Owning Container
- Contiguous row-major storage (`std::vector<T_>`).
- **Move-only** to prevent accidental copies of large maps. Use `Duplicate()` when you explicitly want a deep copy, or `Swap()` / ADL `swap()` to exchange buffers.
- Constructors: default (`0×0`), `(Size)`, `(width, height)`, `(width, height, fillValue)`, `(Size, fillValue)`, and nested `std::initializer_list`.
- **`Grid<bool>`** uses a 1-byte-per-cell `bool` buffer (no `std::vector<bool>` proxy references), so references, views, `ForEach`, and `GridView<bool>` work seamlessly.
- Sizing & assignment:
  - `Recreate(w, h, newValue = T_{})` — discards contents and reallocates.
  - `Resize(w, h, newValue = T_{})` — preserves overlapping region from `(0, 0)`.
  - `ResizeCanvas(w, h, placement_or_point_or_xy, newValue = T_{})` — preserves contents anchored by `Graphics::Placement`, `Point`, or `(x, y)`.
  - `Assign(vec, w, h)` / `Assign(otherView_or_grid, [conv])` — replaces contents (cross-type supported).

### `GridView<T_, Traits_>` — Lightweight Non-Owning View
- Stores pointer, `size`, `stride`, and parent `origin` (for accurate hex row/column parity and bounds metadata).
- Created via `grid.GetView()`, implicit conversion from `Grid`, `Slice(rect)` / `Slice(x, y, w, h)`, `GetRow(r)`, `GetColumn(c)`, or `TransposedView()`.
- Range iteration over rows/columns yields value `GridView` objects (no cached references):
  ```cpp
  for(auto row : map.Rows())    { row.Fill(Tile::Empty); }
  for(auto col : map.Columns()) { /* process column view */ }
  ```
- Utility methods: `GetOrigin()`, `GetBounds()`, `IsCompatible(other)`, `GetData()`, `GetStride()`, `begin()`/`end()`, and `ToGrid([conv])` (materializes into an owning `Grid`).
- Note: `IsEmpty()` is intentionally omitted on `Grid` and `GridView` to avoid ambiguity between "0 cells" and "all cells empty". Use `GetTotalSize() == 0` for dimensions.

### `GridSelection`, `RowSelection`, `ColumnSelection` — Coordinate Lists
- Non-owning selections holding a pointer to the underlying grid buffer plus a list of selected points (`Geometry::PointList<Geometry::Point>`) or row/column indices.
- **Performance note:** Selections are heavier in memory and slower than `GridView` because they store explicit coordinates/indices. Prefer `GridView` / `Slice` for rectangular regions.
- Convert freely:
  - `view.ToSelection()` / `grid.ToSelection()` → `GridSelection`
  - `rowSel.ToGridSelection()` / `colSel.ToGridSelection()` (or implicit conversion) → `GridSelection`
- Inspection: `GetCount()`, `StoreCount(out)`, `GetSize()`, `GetGridSize()`, `GetTotalSize()`, `IsEmpty()`, `Contains(...)`, `GetPoints()`/`GetPoint(i)` (cells), `GetIndices()` (rows/columns), `Duplicate()`.

---

## 3. `GridTraits` & Custom Tile Types

`Grid<T_, Traits_>` defaults `Traits_` to `GridTraits<T_>`. Algorithms automatically pull defaults from `GridType::Traits` so you don't have to pass traits on every call.

`GridTraits` **auto-detects** these member functions on your tile struct when present:
- `bool IsEmpty() const`
- `bool IsWalkable() const`
- `bool IsOpaque() const`
- `float MoveCost() const` *(negative or non-finite values block movement)*

To override defaults (such as `DefaultConnectivity` or `EmptyValue()`), derive a custom traits struct:

```cpp
struct Tile {
    enum Type { Empty, Wall, Grass, Dirt, Water };
    Type type = Empty;

    bool  IsEmpty()    const { return type == Empty; }
    bool  IsWalkable() const { return type != Wall && type != Water; }
    bool  IsOpaque()   const { return type == Wall; }
    float MoveCost()   const { return type == Grass ? 1.5f : (IsWalkable() ? 1.0f : -1.0f); }
};

struct TileTraits : Gorgon::Containers::GridTraits<Tile, TileTraits> {
    static constexpr Gorgon::Containers::Connectivity DefaultConnectivity =
        Gorgon::Containers::Connectivity::Eight;
};

Gorgon::Containers::Grid<Tile, TileTraits> map(32, 24);
```

Built-in specializations also exist for `Graphics::RGBA` and `Graphics::RGBAf`.

---

## 4. Access, Iteration, Filtering & Rebinding

### Element Access & Safe Lookup
- `map(x, y)` / `map(point)` — unchecked in Release, asserted in Debug.
- `map.IsInside(x, y)` / `map.IsInside(point)` — bounds check.
- `map.Get(x, y, defaultValue)` / `map.Get(point, defaultValue)` — returns `defaultValue` when outside bounds.
- `map.ForEach(fn)` — accepts `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`.
- `mask.ForEachTrue(fn)` — zero-allocation walk over truthy cells only (accepts `(int x, int y)`, `(Point)`, `(Point, T&)`, `(int x, int y, T&)`, or `(T&)`).
- Raw/iterator range access: `begin()` / `end()` (random-access `GridIterator` on `Grid`/`GridView`, `GridSelectionIterator` on selections, raw pointers on `Image`/`Bitmap`).

### Filtering & Set Operations
- **`Filter` retains matching cells**; **`Remove` discards matching cells**:
  - `Filter(pred_or_value)`, `KeepEmpty()`, `KeepNotEmpty()`
  - `Remove(pred_or_value)`, `RemoveEmpty()`, `RemoveNotEmpty()`
  - `FilterRandomly(ratio_or_count, [rng])`
  - `RejectFewer(minCount)`, `RejectOver(maxCount)`, `Reject(bool)`, `Reject(pred_or_value, [matchMode])` — rejects the entire selection (returns empty) on failure
  - Available as both **member** and **free** functions on `Grid`, `GridView`, `GridSelection`, `RowSelection`, and `ColumnSelection` (and member functions on `RowRange`/`ColumnRange`; `Reject*` applies to selections).
- `FindRows(pred_or_value, matchMode)` / `FindColumns(pred_or_value, matchMode)` return `RowSelection` / `ColumnSelection` (`MatchMode::All`, `Any`, `None`).
- Set operations (order-preserving, deduplicating):
  - `Containers::Union(a, b)` (or `a | b` on selections)
  - `Containers::Intersect(a, b)` (or `a & b` on selections; returns `GridView` for views)
  - `Containers::Difference(a, b)` (or `a - b` on selections)
  - `Containers::Translate(obj, dx, dy, [bounds])` — shifts a view or selection, optionally clamped to a `Size` or parent `Grid`.

### Rebinding (`On` vs `Rebind`)
- `sel.On(otherGrid)` returns a **new** selection/view pointing at `otherGrid` (even with a different element type/traits!).
- `sel.Rebind(otherGrid)` modifies the selection/view **in place** and returns `void`.

```cpp
// Spawn 5 monsters on empty cells outside player's safe zone:
auto safe = map.Circle(player, 5.0f);
Containers::Difference(map.KeepEmpty(), safe).FilterRandomly(5).Fill(Tile::Monster);

// Compute FoV on map, then write the result onto a Grid<bool> fog-of-war layer:
map.VisibleCells(player, 8.0f).On(visibleMask).Fill(true);
visibleMask.ForEachTrue([&](int x, int y) { DrawTile(x, y); });
```

---

## 5. Mutation, Transforms, Sliding & Gravity

- **Filling & Copying:** `Fill(value)`, `Clear()` (uses `Traits::EmptyValue()`), `Generate(fn)` (`()`, `(Point)`, or `(int, int)`), `RandomFill(...)`, `CopyFrom(src, x, y, [converter])` (cross-type and overlap-safe).
- **Shuffling:** `Shuffle([rng])` works on cells (`Grid`, `GridView`, `GridSelection`), entire rows (`map.Rows().Shuffle()`), and entire columns (`map.Columns().Shuffle()`).
- **Geometric Transforms:** `FlipHorizontal()`, `FlipVertical()`, `Rotate90()`, `Rotate180()`, `Rotate270()`, `Transpose()`, and zero-copy `TransposedView()`.
- **Sliding & Gravity (puzzle / match-3 / Tetris):**
  - `ShiftUp/Down/Left/Right(amount, [fillValue], [callback])` — pushes cells and fills vacated edges.
  - `RotateUp/Down/Left/Right(amount)` — zero-allocation wrap-around.
  - `RemoveRowWithShift(row, dir, [fillValue], [callback])` / `RemoveRowsWithShift(sel, dir, [fillValue], [callback])`
  - `RemoveColumnWithShift(col, dir, [fillValue], [callback])` / `RemoveColumnsWithShift(sel, dir, [fillValue], [callback])`
  - `RemoveWithShift(pred_or_value_or_sel, dir, [fillValue], [callback])` — single-pass gravity compaction.
  - Optional slide callback accepts `(Point, T&, int)`, `(int, int, T&, int)`, `(T&, int)`, `(Point, int)`, or `(int, int, int)`:
    - `void` return: observe/animate with no change to shift amount.
    - `bool` return: `false` acts as `0` (stops the tile now; shift can grow again if more removed cells follow).
    - Integral return: replaces `currentShift` for this and following tiles; a negative value stops the remainder of that row/column while still clearing removed cells.

```cpp
// Match-3 cluster clear with downward gravity:
auto cluster = map.FloodFind(clicked, Connectivity::Four);
map.RemoveWithShift(cluster, ShiftDirection::Down);
```

---

## 6. Spatial & Gaming Algorithms

### Connectivity & Hex Grids
`Connectivity` supports:
- Square: `Four`, `Eight`
- Pointy-top hex: `HexPointyOdd` (alias `HexPointy`), `HexPointyEven`
- Flat-top hex: `HexFlatOdd` (alias `HexFlat`), `HexFlatEven`

All algorithms (`Neighbors`, `NeighborMask`, `FloodFind`, `FloodFill`, `Circle`, `VisibleCells`, `FindPath`, `ReachableCells`) respect `origin` parity automatically even on `Slice` views of hex maps.

### `Neighbors` & `NeighborMask` / `NeighborMasks` (Autotiling)
- `Neighbors(p, [conn])` returns a `GridSelection` of valid in-bounds neighbor cells.
- `NeighborMask(p, [pred], [conn], [outOfBoundsMatches = false])` returns a clockwise `uint8_t` bitmask matching `NeighborBit::Four` (`0..15`), `NeighborBit::Eight` (`0..255`), `NeighborBit::HexPointy` (`0..63`), or `NeighborBit::HexFlat` (`0..63`).
- `NeighborMasks([pred], [conn], [outOfBoundsMatches = false])` computes the entire `Grid<uint8_t>` mask map in one call.
- If `conn` is omitted, the grid's `Traits::DefaultConnectivity` is used. Default match compares `neighbor == center`; custom predicates accept `(center, neighbor)`, `(neighborPos, neighbor)`, or `(neighbor)`.

```cpp
uint8_t mask = map.NeighborMask(p);               // uses Traits::DefaultConnectivity, oob=false
uint8_t wallMask = map.NeighborMask(p, Connectivity::Four, true);
Grid<uint8_t> allMasks = map.NeighborMasks();
```

### Flood Fill & Regions
- `FloodFind(start, [pred], [conn])` — iterative BFS returning a `GridSelection`.
- `FloodFill(start, newValue, [pred], [conn])` — returns the count of modified cells.

### Distance & Circles
- `Circle(center, radius, metric = Euclidean, includeOrigin = true, [conn])` accepts `Point`, `(int, int)`, `Pointf`, or `(float, float)`.
- `DistanceMetric`: `Euclidean`, `Manhattan`, `Chebyshev`, `Octile`, `Hex`, `Walking` (auto-picks `Manhattan`, `Octile`, or `Hex` from connectivity).

### Field of View & RayCasting
- `VisibleCells(origin, maxDistance, [pred], metric, includeWalls, includeOrigin, conn, allowCornerCutting = false)` — 360° visibility.
- `VisibleCells(origin, dirAngle, coneAngle, maxDistance, ...)` — directional cone visibility (radians).
- `RayCast(start, end, [pred], RayCastMode, RayPathMode, maxDistance)` or `RayCast(start, angle, ...)`:
  - `RayCastMode::Minimal` (Bresenham / single-step DDA) vs `RayCastMode::Dense` (supercover — never leaks across diagonal wall seams).
  - `RayPathMode`: `None`, `PathTaken`, `PathIncludingStart`, `PathIncludingHit`, `PathIncludeAll`.
  - Returns `RayHit { bool Hit; Point Point; float Distance; GridSelection Path; }`.

### Pathfinding & Movement Range
- `FindPath(start, goal, [float &totalCost], [conn], [allowCornerCutting = false])` — weighted A* using `Traits::IsWalkable` and `Traits::MoveCost(from, to)`. When provided, `totalCost` is `0.0f` if `start == goal` or `+infinity` if unreachable.
- `ReachableCells(origin, maxCost, [conn], [includeOrigin = true], [allowCornerCutting = false])` — single-pass Dijkstra returning all cells reachable within a movement/AP budget (supports fractional costs `< 1.0f` and unwalkable starting tiles).

### Extrema
- `Min`, `Max`, `MinMax` (single-pass `std::pair<min, max>`), `MinLocation`, `MaxLocation` (optional custom comparator `comp(a, b)`).

### Morphological Operations
- `Erode`, `Dilate`, `Open`, `Close`, and `HitOrMiss` work on `Grid`, `GridView`, and `GridSelection`, returning a `GridSelection` of surviving/matching cells.
- Kernel options (default: `Traits::DefaultConnectivity`):
  - `Connectivity` (`Four`, `Eight`, hex variants)
  - `float` / `double` circular radius
  - `int` square size or `Geometry::Size` rectangular size
  - `GridSelection` (default center: bounding-box center; unselected cells are don't-care in `HitOrMiss`)
  - `Grid` / `GridView` (default center: `size / 2`)
- `HitOrMiss` also accepts a pair of `GridSelection` kernels `(hitKernel, missKernel, [center], [outOfBounds])`.
- On `Grid` / `GridView`, an optional leading cell predicate selects foreground cells (defaults to `!Traits::IsEmpty(cell)`). Trailing `bool outOfBounds = false` controls boundary treatment.

### Pattern Search
- `SearchPattern(pattern, [pred])` finds all matching top-left anchor coordinates in row-major order and returns them as a `GridSelection`.
- `pattern` may be a `Grid`, `GridView`, or `GridSelection` (unselected cells act as don't-care, normalized to the selection's bounding box).
- Default matching uses `cell == patCell`; custom predicates accept `(const T&, const P&)` or `(Point gridPos, const T&, const P&)`.

---

## 7. Operators

- **Equality:** Heterogeneous `==` / `!=` between `Grid` and `GridView`.
- **Arithmetic:** Unary `+`/`-`, binary `+`/`-`/`*`/`/`/`%` (grid/view & scalar L/R), compound `+=`/`-=`/`*=`/`/=`/`%=` (including scalar RHS on selections).
- **Boolean Logic (`Grid<bool>`):** `!`, `&`, `|`, `^`, `&=`, `|=`, `^=`.

---

## 8. `Image` & `Graphics::Bitmap` Interop

Both `Containers::Image` and `Graphics::Bitmap` expose `GridView` wrappers and conversion helpers:
- `GetGridView([channel])`, `GetRGBAView()`, `GetRGBAfView()` (`Image` only — `Bitmap` stores `Byte` channels).
- `ToGrid([channel])`, `ToRGBAGrid()`, `ToRGBAfGrid()`.
- `GetTotalSize()` and raw channel-buffer `begin()`/`end()`.

```cpp
// Export a tile map to PNG with zero temporary Grid:
Gorgon::Graphics::Bitmap bmp(map.GetSize(), Gorgon::Graphics::ColorMode::RGBA);
bmp.GetRGBAView().CopyFrom(map, 0, 0, [](const Tile &t) { return TileColor(t.type); });
bmp.ExportPNG("map.png");
```

---

## 9. Serialization (JSON & Binary `Resource::Grid`)

### Opt-in JSON (`<Gorgon/Containers/Grid/JSON.h>`)
Format: `{"Width": w, "Height": h, "Data": [[row0...], [row1...], ...]}` (decode accepts PascalCase or lowercase keys).
- Functions: `ToJSON`, `GridFromJSON`, `FromJSON`, `SaveJSON`, `LoadJSON`.
- Cell conversion priority: `Traits_::ToJSON`/`FromJSON` → `cell.ToJSON()`/`T_::FromJSON` → `DefineStructMembers` reflection → `Encoding::ToValue`/`FromValue` (supports upgraded `DefineEnumStrings` enums as strings and plain enums as ints).

### Binary Resource (`<Gorgon/Resource/Grid.h>`)
- Type-erased `Resource::Grid` (`GID::Grid`), ideal for shipping compact game maps.
- Automatically narrows integral/enum payloads to the smallest fixed-width type (`Bool`, `UInt8`, `Int8`, `UInt16`, ..., `Float32`, `Float64`, `VectorInt`, `Custom`), compresses with `GID::LZMA` by default, and supports late loading + `Discard()`.
- Zero-copy projection overloads let you save a single field from rich tile structs without building a temporary `Grid`:
  ```cpp
  Gorgon::Resource::File file;
  auto &res = file.Root().CreateNew<Gorgon::Resource::Grid>();
  res.FromGrid(map, [](const Tile &t) { return t.type; }); // auto-narrowed to UInt8
  file.Save("map.gor");
  ```
- Opt-in `<Gorgon/Resource/GridJSON.h>` adds `Resource::ImportJSON` and `Resource::ExportJSON` to convert between JSON and binary `.gor` maps.

---

## 10. Operation Compatibility Matrix

Legend: **`M`** = member function, **`F`** = free function, **`A`** = implicit conversion, **`A*`** = requires explicit `.GetView()`/`.GetRGBAView()` for C++17 template deduction, **`—`** = not supported / not applicable.

### Dimensions, Bounds & Metadata

| Operation | `Grid` | `GridView` | `GridSelection` | `RowSelection` | `ColumnSelection` | `RowRange` | `ColumnRange` | `Image` | `Bitmap` |
|---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|
| `GetWidth()` / `GetHeight()` | M | M | — | — | — | M (H) | M (W) | M | M |
| `GetSize()` | M | M | M | M | M | — | — | M | M |
| `GetGridSize()` | — | — | M | M | M | — | — | — | — |
| `GetTotalSize()` | M | M | M | M | M | — | — | M | M |
| `GetCount()` | — | — | M | M | M | M | M | — | — |
| `StoreCount(out)` | — | — | M | M | M | — | — | — | — |
| `IsEmpty()` | — | — | M | M | M | — | — | — | — |
| `IsInside(x, y)` / `(Point)` | M | M | M | — | — | — | — | M | M |
| `Contains(...)` | — | — | M | M | M | — | — | — | — |
| `GetData()` / `GetStride()` | M | M | M | M | M | — | — | M (data) | M (data) |
| `GetOrigin()` / `GetBounds()` | — | M | — | M (origin) | M (origin) | — | — | — | — |
| `IsCompatible(other)` | — | M | — | — | — | — | — | — | — |
| `GetPoints()` / `GetIndices()` | — | — | M (pts) | M (idx) | M (idx) | — | — | — | — |

### Access, Iteration, Views & Mutation

| Operation | `Grid` | `GridView` | `GridSelection` | `RowSelection` | `ColumnSelection` | `RowRange` | `ColumnRange` | `Image` | `Bitmap` |
|---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|
| `operator()` / `Get(p, def)` | M | M | — | — | — | — | — | M (`()`) | M (`()`) |
| `begin()` / `end()` | M | M | M | M | M | M | M | M | M |
| `Slice` / `GetRow` / `GetColumn` / `Rows` / `Columns` | M | M | — | — | — | — | — | — | — |
| `ToGrid(...)` / `Duplicate()` | M | M (`ToGrid`) | M (`Dup`) | M (`Dup`) | M (`Dup`) | — | — | M | M |
| `ToSelection()` / `ToGridSelection()` | M (`ToSel`) | M (`ToSel`) | — | M | M | — | — | — | — |
| `Swap()` / `swap()` | M, F | M, F | M, F | M, F | M, F | — | — | M | M |
| `On(target)` / `Rebind(target)` | — | M | M | M | M | — | — | — | — |
| `Recreate` / `Resize` / `ResizeCanvas` / `Assign` | M | — | — | — | — | — | — | M (Res/Asg) | M (Res/Asg) |
| `Fill` / `Clear` / `CopyFrom` | M | M | M (F/C) | M (F/C) | M (F/C) | — | — | M (`Clear`) | M (`Clear`) |
| `Generate` / `RandomFill` / `Shuffle` | M, F | M, F | M, F | M, F | M, F | M, F (`Shuf`) | M, F (`Shuf`) | A* | A* |
| `Flip*` / `Rotate90/180/270` / `Transpose` / `TransposedView` | M | M (Flip/R180/TV) | — | — | — | — | — | — | — |

### Filtering, Set Operations & Gaming Algorithms

| Operation | `Grid` | `GridView` | `GridSelection` | `RowSelection` | `ColumnSelection` | `RowRange` | `ColumnRange` | `Image` | `Bitmap` |
|---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|:---:|
| `Filter` / `KeepEmpty` / `KeepNotEmpty` | M, F | M, F | M, F | M, F | M, F | M | M | A* | A* |
| `Remove` / `RemoveEmpty` / `RemoveNotEmpty` | M, F | M, F | M, F | M, F | M, F | M | M | A* | A* |
| `FilterRandomly(ratio/count)` | M, F | M, F | M, F | M, F | M, F | M | M | A* | A* |
| `Reject` / `RejectFewer` / `RejectOver` | — | — | M, F | M, F | M, F | — | — | — | — |
| `FindRows` / `FindColumns` | M, F | M, F | — | — | — | — | — | A* | A* |
| `Union` / `Intersect` / `Difference` / `Translate` | — | F | F | F | F | — | — | A* | A* |
| `ForEach` / `ForEachTrue` | M, F | M, F | M, F | M, F | M, F | — | — | A* | A* |
| `Neighbors` / `NeighborMask` / `NeighborMasks` | M, F | M, F | — | — | — | — | — | A* | A* |
| `FloodFind` / `FloodFill` | M, F | M, F | — | — | — | — | — | A* | A* |
| `Circle` / `VisibleCells` / `RayCast` | M, F | M, F | — | — | — | — | — | A* | A* |
| `FindPath` / `ReachableCells` | M, F | M, F | — | — | — | — | — | A* | A* |
| `Min` / `Max` / `MinMax` / `MinLocation` / `MaxLocation` | M, F | M, F | M, F | M, F | M, F | — | — | A* | A* |
| `Erode` / `Dilate` / `Open` / `Close` / `HitOrMiss` | M, F | M, F | M, F | — | — | — | — | A* | A* |
| `SearchPattern` | M, F | M, F | — | — | — | — | — | A* | A* |
| `Shift*` / `Rotate*` / `Remove*WithShift` | M, F | M, F | — | — | — | — | — | A* | A* |
