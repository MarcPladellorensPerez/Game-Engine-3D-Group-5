# MotorVJ - Motor 3D - E2 - Editor del Motor

**MotorVJ** es un motor 3D con editor desarrollado en C++ para la asignatura de **Motores de Videojuegos** del CITM UPC. En esta segunda entrega el visualizador de la Entrega 1 pasa a ser un editor: escenas con jerarquía, cámara como componente, formato propio en Library, gestión de recursos, guardado y carga de escenas y modo Play.

* **Repositorio:** [https://github.com/MarcPladellorensPerez/Game-Engine-3D-Group-5](https://github.com/MarcPladellorensPerez/Game-Engine-3D-Group-5)

---

## Integrantes del Grupo 5

* **Marc Pladellorens Pérez**
  * GitHub: [@MarcPladellorensPerez](https://github.com/MarcPladellorensPerez)
  * Rol: Editor (ImGui), separación en ModuleScene, reparentado en la jerarquía, serialización de escenas, Time Manager con Play/Pause/Stop y ventana de Assets.
* **Montserrat Medina Chávez**
  * GitHub: [@montse4](https://github.com/montse4)
  * Rol: Cámara como componente, cámara del editor (orbit y foco), frustum culling, octree y mouse picking.
* **Aidan Albero García**
  * GitHub: [@IDK-oss52](https://github.com/IDK-oss52)
  * Rol: Importado de la jerarquía del FBX, escena Street, formato propio, ficheros .meta y ModuleResources con conteo de referencias.

---

## Ejecutar la Release

1. Descomprime el zip de la entrega.
2. Abre la carpeta `MotorVJ` y ejecuta `MotorVJ.exe`. Las carpetas `assets` y `Library` deben estar junto al ejecutable.
3. Al arrancar, el motor revisa `assets/`, crea o actualiza los ficheros `.meta` y genera la carpeta `Library/` con el formato propio. Después carga automáticamente la escena **Street environment**.

## Compilar desde el código

1. Clona el repositorio:
   ```bash
   git clone https://github.com/MarcPladellorensPerez/Game-Engine-3D-Group-5.git
   ```
2. Ejecuta **`pou.bat`**. Si el equipo no tiene `vcpkg` lo descarga, genera la solución de Visual Studio con CMake, instala las dependencias de `vcpkg.json` y deja **MotorVJ** como proyecto de inicio con la raíz del repositorio como directorio de trabajo.
3. En Visual Studio elige **Release** o **Debug** (x64) y pulsa **F5**.

---

## Controles

### Cámara del editor
* **Clic derecho + WASD:** movimiento libre en primera persona.
* **Clic derecho + Q / E:** bajar / subir.
* **Shift:** aumenta la velocidad de movimiento.
* **Alt + clic izquierdo y arrastrar:** orbitar alrededor del objeto seleccionado (o del punto de referencia si no hay ninguno).
* **Rueda del ratón** o **Alt + clic derecho y arrastrar:** zoom.
* **Botón central y arrastrar:** desplazar la vista.
* **F:** enfocar el objeto seleccionado.

### Atajos del editor
* **Ctrl + N:** nueva escena.
* **Ctrl + S:** guardar escena.
* **Ctrl + P:** Play / Stop.
* **Ctrl + Z / Ctrl + Y (o Ctrl + Shift + Z):** deshacer / rehacer.
* **Ctrl + C / Ctrl + V / Ctrl + X / Ctrl + D:** copiar, pegar, cortar y duplicar el GameObject seleccionado.
* **Supr:** borrar el GameObject seleccionado, o el asset seleccionado si la ventana de Assets tiene el foco.
* **Ctrl + Shift + R:** restablecer la disposición de las ventanas.

---

## Funcionalidades de la Entrega 2

### Jerarquía y transformaciones
* Crear GameObjects vacíos, cámaras y primitivas, en la raíz o como hijos del seleccionado (menú **Create** y menú contextual de la jerarquía).
* Borrar GameObjects con sus hijos.
* Reparentar arrastrando un GameObject sobre otro en la jerarquía, o a la zona de la raíz. Se conserva la posición en el mundo, se puede deshacer y no se permite mover un objeto dentro de sus propios hijos.
* Edición de posición, rotación y escala en el Inspector, con deshacer y rehacer.

### Cámara
* La cámara es un componente (`ComponentCamera`). En el Inspector se editan el FOV vertical, los planos near y far, el color de fondo y si es la cámara principal; el FOV horizontal y la relación de aspecto se muestran calculados.
* La cámara del editor usa ese mismo componente.

### Formato propio y Library
* Cada asset de `assets/` tiene su fichero `.meta` con su UID y sus opciones de importado.
* Al importar se generan en `Library/` los ficheros propios (`.cmodel`, `.cmesh` y `.ctex`), nombrados con el UID del recurso.
* La carpeta `Library/` se puede borrar: se vuelve a generar al arrancar a partir de `assets/` y de los `.meta`.

### Gestión de recursos
* `ModuleResources` carga cada malla y textura una sola vez y lleva la cuenta de cuántos componentes la usan.
* La ventana **Resources & References** (menú **View**) muestra todos los recursos, si están cargados y su número de referencias.

### Escenas
* **File > New / Open / Save / Save As** guarda y carga escenas en `assets/Scenes/*.scene` (JSON con RapidJSON).
* Se guardan todos los GameObjects con su UID, su padre y sus componentes. Las mallas y texturas se guardan por UID del recurso.
* Si hay cambios sin guardar, el motor pregunta antes de abrir otra escena, crear una nueva o salir.

### Play / Pause / Stop
* Barra de herramientas sobre la vista de escena con **Play/Stop**, **Pause/Resume**, **Step** y velocidad del juego.
* Al pulsar Play se guarda el estado de la escena en memoria; al pulsar Stop se restaura tal como estaba.
* El marco de la vista se vuelve azul mientras se juega y naranja en pausa.
* La sección **Time** de la ventana Configuration muestra el reloj real (tiempo desde el arranque, delta real y número de frames) y el reloj de juego (tiempo, delta y escala).

### Ventana de Assets
* Árbol de carpetas de `assets/` y contenido de la carpeta abierta, con el tipo de cada fichero.
* Al seleccionar un asset, el Inspector muestra su ruta, tipo, tamaño, UID, si está en uso y los ficheros que ha generado en Library.
* Doble clic: un modelo se añade a la escena, una escena se abre y una textura se aplica al GameObject seleccionado.
* Se puede arrastrar un asset de la ventana a la vista de escena.
* Borrar un asset elimina también su `.meta` y sus ficheros de Library (los que comparte con otro asset se conservan). No se puede borrar un asset que se está usando.

---

## Ventanas del editor

* **Scene:** vista 3D del motor con la barra de Play.
* **Hierarchy:** árbol de GameObjects de la escena con arrastrar y soltar y menú contextual.
* **Inspector:** componentes del GameObject seleccionado (Transform, Mesh, Texture y Camera) o información del asset seleccionado.
* **Assets:** navegación por `assets/`.
* **Console:** registro del motor con filtro, copiar, limpiar y colores para avisos y errores.
* **Configuration:** rendimiento (FPS y ms), ventana, renderer, cámara, Time y hardware.
* **Resources & References:** recursos cargados y conteo de referencias.
* **About:** información del motor, integrantes, librerías y licencia.

---

## Librerías utilizadas

SDL3, glad (OpenGL 4.6), Dear ImGui, Assimp, DevIL, GLM y RapidJSON. Sus licencias están en la carpeta `Licences/`.

## Licencia

Este proyecto está bajo la **Licencia MIT**. Consulta el archivo `LICENCE.md`.
