# Lanzador QA `doki`

`doki` es la interfaz gráfica para preparar, validar y ejecutar solicitudes
de `minos check` (incluidas comparaciones `--compare` entre proveedores o
configuraciones) sin escribir la línea de órdenes a mano. Descubre
dinámicamente el formulario mediante `minos describe` y delega validación y
ejecución a `minos serve`.

Las opciones y reglas del comprobador están documentadas en
[tools/minos/README.md](../minos/README.md).

Se instala con el componente `qa` junto a `minos.exe` y `ayther_runtime.exe`.
La interfaz es bilingüe (`es` por defecto, `en`).

## Uso

1. **Abrir `doki.exe`.** El formulario arranca limpio y consulta `minos serve`
   (`describe`) para poblar las secciones y opciones disponibles.
2. **Elegir materiales:**
   - **ROM:** imagen del juego.
   - **Tomas:** archivos `.ayr` / `.arp` (reordenables y repetibles).
   - **Guiones de mando:** archivos `.timeline` / `.toml` (`timeline` 006 y
     `timeline 2.0`), con soporte de selectores de estado por núcleo.
   - **Pack:** opcional (sin pack se muestra «Sin pack»).
   - **Rutas pegadas:** elimina comillas dobles externas (p. ej. "Copiar como
     ruta de acceso" en Windows) antes de validar y registrar.
3. **Comparación lado a lado (`--compare`):** al activar «Comparar lados», se
   habilitan los campos del lado `b` (`--b-runtime`, `--b-provider`,
   `--b-core`, `--b-core-option`) y las tolerancias (`--tolerance-hd`,
   `--tolerance-audio`, `--blocking-axes`).
4. **Validar e iniciar:** cada cambio dispara una validación asíncrona contra
   `minos serve` (`validate`). El botón «Iniciar» sólo se habilita sin errores.
   «Cancelar» detiene la ejecución en curso.
5. **Progreso y veredicto:** durante una comparación muestra el progreso por
   posición y lado (p. ej. «Posición 1 · Lado b») y, al terminar, el veredicto
   global, el veredicto por posición y el resultado por eje (`inputs`, `hd`,
   `audio`, `video`, `game_state`), junto con los textos localizados en español
   e inglés.

## Opciones de prueba automática de `doki.exe`

- `--smoke-frames <n>`: dibuja `<n>` frames en modo automático y sale.
- `--self-test`: ejecuta autocomprobación de interfaz sin interacción manual.

## Compilación

```powershell
$env:AYTHER_ENGINE_PREFIX = & ./tools/bootstrap_ayther_engine_qa.ps1
cmake --preset windows-qa
cmake --build --preset windows-qa --target doki minos ayther_runtime

# Con proveedor nativo Tessera
$env:AYTHER_ENGINE_PREFIX = "$(& ./tools/bootstrap_ayther_engine_qa.ps1 -Variant engine-vpx-native);$(& ./tools/bootstrap_tessera.ps1)"
cmake --preset windows-qa-native
cmake --build --preset windows-qa-native --target doki minos ayther_runtime
```

- **Dependencias:** SDL3 y Dear ImGui (`sdl3-renderer-binding`, `sdl3-binding`,
  `vulkan-binding` en `vcpkg.json`).
- **Estructura:** modelo puro separado en `doki_model` (formulario,
  validación, secciones, resumen, progreso de comparación y textos).

## Pruebas

```powershell
ctest --preset windows-ci -R "^doki_" --output-on-failure
```
