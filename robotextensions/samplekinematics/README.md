# RoboDK Robot Kinematics Interface

This folder shows how to build a **custom kinematics library** for RoboDK. Unlike the plugins in the rest of this repository (which extend RoboDK's UI and behavior via `IAppRoboDK`), a kinematics library replaces the forward/inverse kinematics solver RoboDK uses for a specific robot. This makes it possible to integrate robots with non-generic kinematics (for example, non-spherical wrists) or to plug in a proprietary/vendor solver instead of RoboDK's default iterative solution.

Robot kinematics libraries are supported since **RoboDK 6.0**. The four-function interface described here needs **RoboDK 6.0.6** or later (6.0.5 and earlier used a different set of signatures).

## What it is

`samplekinematics` compiles to a small, dependency-free shared library (DLL/SO/DYLIB) that exports four C functions:

- **`SolveFK`** — forward kinematics: joints → flange pose.
- **`SolveFK_CAD`** — forward kinematics including the pose of every intermediate joint, used to drive the 3D robot model.
- **`SolveIK`** — inverse kinematics: pose → one or more joint solutions (with an optional list of alternate configurations).
- **`Joints2Config`** — computes the robot configuration flags (front/rear, upper/lower arm, flip) for a given joint set.

Each function can return `-1` to fall back to RoboDK's own generic/default calculation, so you only need to implement the functions your robot actually requires.

`samplekinematics.cpp` includes a fully working reference implementation of a generic serial robot (DHM-based forward kinematics, matrix multiplication/inversion helpers, and accessors for the robot's base/tool adaptors, joint limits, joint senses and DHM parameters passed in via `ptr_robot`). It is meant to be read and adapted, not used as-is — the `SolveIK` sample in particular just returns two dummy joint solutions.

## The interface

| Function | Returns |
|---|---|
| `int SolveFK(const double *joints, double pose[16], const void *ptr_robot)` | `1` valid, `0` no solution (joints out of limits), `-1` use RoboDK's default forward kinematics |
| `int SolveFK_CAD(const double *joints, double pose[16], double *joint_poses, int max_poses, const void *ptr_robot)` | same as `SolveFK`; also fills `joint_poses` with one pose per link: index 0 is the base, index `i+1` the pose after joint `i` (`max_poses` × 16 doubles are available, at least `nDOFs + 1`) |
| `int SolveIK(const double pose[16], double *joints, double *joints_all, int max_solutions, const double *joints_approx, const void *ptr_robot)` | the number of solutions (at most `max_solutions`), `0` target out of reach, `-1` use RoboDK's default iterative solver. `joints` receives the chosen solution and `joints_all` every candidate (**12 doubles per solution**, whatever the number of joints; the chosen solution should be among them). `joints_approx` holds the current joints, to pick the closest solution |
| `int Joints2Config(const double *joints, double config[3], const void *ptr_robot)` | `1` use the provided flags `[rear, lower-arm, flip]` (0 or 1 each), `-1` let RoboDK compute them |

Units and layouts:

- Joints are in **degrees** (revolute) or **millimetres** (prismatic), in the order RoboDK shows them.
- A pose is a 4×4 homogeneous matrix stored **column-major** in 16 doubles: `[nx,ny,nz,0, ox,oy,oz,0, ax,ay,az,0, x,y,z,1]`, positions in millimetres. It is the robot flange with respect to the robot base, without the active tool or reference frame.
- The DH/base/tool values read from `ptr_robot` are in millimetres and **radians**.

### The robot parameters (`ptr_robot`)

Every call receives `ptr_robot`, an opaque, read-only table of doubles describing the robot item, with 20 values per row. The accessors at the top of `samplekinematics.cpp` read these rows:

| Row | Content |
|---|---|
| 1 (column 1) | number of degrees of freedom |
| 3 (columns 4+) | joint senses, `+1` or `-1` per joint |
| 9 | base adaptor `[x, y, z, w, p, r]` (mm, rad) — from the robot base to the first DH frame |
| 10 + j | DHM parameters of joint j: `[alpha (rad), a (mm), theta (rad), d (mm), prismatic flag]` |
| 28 | tool adaptor `[x, y, z, w, p, r]` (mm, rad) — from the last DH frame to the flange |
| 30 / 31 | lower / upper joint limits (deg or mm) |
| 90 | robot name, one character per double, NUL-terminated (59 characters at most) |

**What RoboDK exposes:** the name, number of axes, joint senses, joint limits and adaptors are always available. **The DH table (rows 10 and up) is not provided for the robots of the RoboDK library**, so a library cannot, in general, read the kinematic model of the robot from `ptr_robot` — the sample's forward kinematics only work for a mechanism whose DH table RoboDK exposes. A library for a library robot carries its own model (a hardcoded DH table, a closed-form solution, a URDF next to the library, ...) and uses the robot name to select it. Return `-1` from the functions you do not implement.

## Building

This is a plain qmake project — it does not depend on Qt at all (`CONFIG -= qt`, `TEMPLATE = lib`):

```bash
qmake samplekinematics.pro
make            # or nmake/jom on Windows, from a Visual Studio developer prompt
```

By default the `.pro` file places the compiled library directly into RoboDK's `robotextensions` folder, so RoboDK must be closed while you build and restarted afterwards (the folder is read at startup):

- **Windows release:** `C:/RoboDK/bin/robotextensions`
- **Windows debug:** `C:/RoboDK/bind/robotextensions`
- **macOS:** `~/RoboDK/RoboDK.app/Contents/MacOS/robotextensions`
- **Linux:** `~/RoboDK/bin/robotextensions`

To build somewhere else, pass the folder to qmake: `qmake samplekinematics.pro "DESTDIR_ROBOTEXTENSIONS=/path/of/your/choice"`.

To trace every call on the standard output, build with `DEFINES += SAMPLEKINEMATICS_DEBUG` (uncomment it in the `.pro` file). Leave it off in a library you ship: RoboDK calls `SolveFK` thousands of times per second.

## Using it in RoboDK

1. Double-click the robot in the station tree.
2. Select **Parameters**.
3. Under **Robot Kinematics**, click **Options**.
4. Click **Select Library** and choose your compiled library.

Or from the API (RoboDK 6.2.5 and later), with the file name without its extension — the library must already be in the `robotextensions` folder when RoboDK starts:

```python
robot.setParam("KinematicsLibrary", "samplekinematics")   # "OK", or "Library not found"
robot.setParam("KinematicsLibrary", "")                   # returns the linked library, or "Default"
robot.setParam("KinematicsLibrary", "Default")            # back to RoboDK's own kinematics
```

The link is saved with the station or the `.robot` file.

More information: [RoboDK Plug-In documentation — Link Custom Kinematics](https://robodk.com/doc/en/PlugIns/index.html#LinkKinematics).

## Real-world example: FANUC CRX kinematics

For a production-grade example of this interface in use, see [frfournier/robodk_crx_kinematics](https://github.com/frfournier/robodk_crx_kinematics), a community project that implements custom kinematics for the FANUC CRX collaborative robot family (CRX-5iA, CRX-10iA, CRX-10iA-L, CRX-30iA).

The FANUC CRX has a non-spherical wrist, which RoboDK's default generic/iterative solver cannot handle reliably — the project instead implements a closed-form geometric solver (based on published research by M. Abbes and G. Poisson) that reduces the 6-axis inverse kinematics problem to 1D root finding, enumerates valid postures, and verifies candidates via forward kinematics. It implements all four callbacks described above (`SolveFK`, `SolveFK_CAD`, `SolveIK`, `Joints2Config`), builds on the Eigen linear algebra library, and includes a Python-based regression test suite alongside pre-configured robot/station assets.
