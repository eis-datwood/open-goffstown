# Silver 2019 Q5

The model is an original approximation. Wheel design, trim, paint shade and interior are provisional. The [US brochure, technical specifications](https://www.auto-brochures.com/makes/Audi/Q5/Audi_US%20Q5_2019.pdf#page=10) gives a 111 inch wheelbase, 183.6 inch length, 65.3 inch height and 84.3 inch width across mirrors. The bumper overhangs are fitted to the published length. The side silhouette, headlamps, wheels and rear fascia draw on three private SQ5 reference views. The model keeps silver paint and omits the SQ5 and dealer badging.

## Rebuild from the repository root

Run in a separate background process. The generator starts with an empty scene and regenerates Q5.blend and both FBX files. Tested with Blender 5.1.2. The vehicle faces +X. The body origin is at road height halfway between axles. The wheel export is centered on its hub with a Y axle. Each paint.json entry contains linear RGB, metallic and roughness.

```powershell
& C:\tools\Blender\blender.exe -b --factory-startup --python-exit-code 1 -P blender/scripts/q5.py
$project = (Resolve-Path src/OpenGoffstown/OpenGoffstown.uproject).Path
$script = (Resolve-Path blender/scripts/import_q5.py).Path
& C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe $project -EnablePlugins=PythonScriptPlugin "-ini:Engine:[ConsoleVariables]:Interchange.FeatureFlags.Import.FBX=False" -run=pythonscript "-script=$script" -unattended -nullrhi -nosound -nop4
```

Verify the Q5 in AleneTown. Approach the left side to drive. Check the view through the one-sided windshield, steer at full lock, brake and reverse. The original SportsCar skeletal asset supplies collision and the Chaos rig. Wheel offsets in GoffCar.cpp match the model. The visual meshes have no independent collision.
