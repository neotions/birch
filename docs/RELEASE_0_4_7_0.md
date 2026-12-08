# Birch 0.4.7.0 Alpha

The Laboratory has a **Lighting Chamber** on the west side of Central Hall, past the Environment entrance. Find it on the **M** map. The two switches start off. Look at either switch and press **F** (controller **X**) to toggle it independently. Compare warm only, cool only, and the overlap on the same three stepped surfaces.

The switches and fixtures are entities using the existing interaction events. The native renderer reads a bounded volume with two direct diffuse point lights and an indoor ambient level. Every native world uses the same shader path, with the volume disabled unless the world provides one. This first implementation does not cast shadows, bounce light, add bloom, or change water shading. The WebGL preview keeps its existing shading.

The movement API research remains separate; this update does not introduce sliding.

## Follow-up for 0.4.7.1

A native view-aligned spotlight API supports the Laboratory flashlight item. Press **F** on its pedestal, equip slot **6**, then left-click to toggle it. It starts off, does not light while stowed, is not persisted, and uses a soft-edged cone rather than changing scene exposure. This version does not cast flashlight shadows. Opaque surface alpha now rejects water shading even with interpolation rounding.
