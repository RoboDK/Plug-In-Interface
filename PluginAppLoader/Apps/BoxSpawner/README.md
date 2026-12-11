# Box Spawner

The Box Spawner Add-in for RoboDK adds boxes to your station with one click or from a running robot program.

It removes the manual work of creating, sizing and placing parts, so you can simulate conveyor-fed pick-and-place, palletizing and material handling cells with a steady flow of realistic, slightly varied boxes.

![Boxes spawned on a conveyor with the Box Spawner Add-in](./docs/box-spawner.png)

Find it in **Utilities - Box Spawner**, or use the **Spawn** and **Edit Spawner(s)** buttons in the toolbar.

## Features

- **One-click boxes:** Spawn a box of the size you need, in millimeters or inches, named after its dimensions.
- **Spawn anywhere:** Create boxes at any reference frame of your station, such as the start of a conveyor.
- **Conveyor attachment:** Attach each new box to the closest conveyor, or to a frame you choose, so it moves with the belt.
- **Realistic variation:** Randomize the position, orientation and size of each box to test your cell with imperfect parts.
- **Multiple spawners:** Keep separate settings for different box types or spawn points, each with its own Spawner ID.
- **Spawn from programs:** Add a script to your station and spawn boxes while a robot program runs.

## Usage

Open **Edit Spawner(s)**, enter a Spawner ID, and set the box size, spawn location, conveyor attachment and randomization. The **Spawn** button uses Spawner ID 0.

![Box Spawner settings](./docs/settings.png)

To spawn boxes during a simulation, select **Utilities - Box Spawner - Add Script** and call it from a program: `Call SpawnBox(1)` spawns a box with the settings of Spawner ID 1.

**Note:** To attach boxes to the closest conveyor, the conveyor must be within the **Maximum conveyor distance** of the spawn location (500 mm by default). Increase it if your spawn frame is further away.
