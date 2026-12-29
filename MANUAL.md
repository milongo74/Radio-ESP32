# Manual de Instrucciones — Radio Wi-Fi

Guía rápida de uso para el día a día.

---

## 1. Encendido y reposo (*Standby*)

* Al enchufar la radio (o tras un corte de luz), arranca siempre en **modo reposo** (*Standby*) con el sonido apagado, para evitar que empiece a sonar sola.
* En reposo, la pantalla muestra de forma rotativa el **reloj**, el **tiempo** y la **tarjeta diaria** (refranes, efemérides o recordatorios) con brillo reducido.
* **Modo noche (`01:00` – `06:00`):** la pantalla se apaga automáticamente para no molestar. Si pulsas cualquier flecha de la cruceta (`▲`, `▼`, `◀`, `▶`), la pantalla se enciende unos segundos para ver la hora sin encender el sonido.

---

## 2. Botones de la cruceta

| Botón | Con la radio sonando | En modo reposo (*Standby*) |
|---|---|---|
| **`OK`** (centro) — *pulsación corta* | Poner en reposo (apagar sonido) | Encender la radio (última emisora) |
| **`▲` / `▼`** (arriba / abajo) | Subir / bajar volumen *(mantener para ajuste rápido)* | Encender la pantalla brevemente (de noche) |
| **`◀` / `▶`** (izquierda / derecha) | Emisora anterior / siguiente *(mantener para avanzar)* | Cambiar manualmente la vista en pantalla (reloj, tiempo, diario) |
| **`OK`** — *mantener 8 s* | Abrir o cerrar el **portal de configuración Wi-Fi** | Abrir o cerrar el **portal de configuración Wi-Fi** |

---

## 3. Botones de memoria (*Presets* `1` – `5`)

* **Cargar una emisora favorita:** pulsa brevemente el botón del `1` al `5`. Funciona tanto con la radio encendida como desde reposo (la enciende directamente en esa emisora).
* **Guardar una emisora favorita:** con la radio sonando en la emisora que quieras memorizar, **mantén pulsado** el botón (`1` al `5`) durante **2 segundos** hasta ver la confirmación en pantalla.

---

## 4. Radio a la carta (elegir música desde el móvil)

Al final del dial encontrarás **Radio a la carta**, que muestra un **código QR** en la parte izquierda de la pantalla:

1. Apunta con la cámara de cualquier móvil al código QR de la pantalla y abre el enlace *(no hace falta instalar ninguna app ni estar en el mismo Wi-Fi)*.
2. En la pestaña **Radio a la carta**, busca una o varias canciones (o un artista) y pulsa **Empezar aquí** o **A la cola**. Al terminar, la radio seguirá sola con música similar.
3. En la pestaña **Radio Abuela**, también puedes buscar canciones y añadirlas de forma permanente a la lista de **Radio Abuela** (o ponerlas a continuación).
4. En la pestaña **Eventos**, puedes añadir o borrar recordatorios y cumpleaños que aparecerán en la pantalla de la radio en modo reposo.
5. En la pestaña **Emisoras**, puedes reordenar el dial con `▲` / `▼` u ocultar emisoras sin borrarlas (para volver a mostrarlas cuando quieras). Los cambios se aplican al pasar la radio a reposo o al arrancar, y tus 5 memorias (*presets*) siguen apuntando a sus emisoras aunque cambien de posición.
6. Si quieres tenerla siempre a mano sin volver a escanear el QR, pulsa **«Instalar "La radio de la abuela" en este móvil»** al final de la página para añadir el icono directamente a la pantalla de inicio (se actualiza sola automáticamente).
7. Si cambias de emisora o apagas la radio, **Radio a la carta** se limpia sola tras 20 minutos sin uso.

---

## 5. Conectar o cambiar de red Wi-Fi

Si llevas la radio a otra casa o cambias de router:

1. **Activa el modo configuración:**
   * Si la radio no encuentra el Wi-Fi anterior, activará este modo automáticamente tras **2 minutos**.
   * También puedes abrirlo en cualquier momento **manteniendo pulsado `OK` durante 8 segundos** hasta que aparezca `Radio-Config` en la pantalla.
2. En tu móvil, abre los ajustes de Wi-Fi y conéctate a la red **`Radio-Config`** *(no tiene contraseña)*.
3. Se abrirá automáticamente la página de configuración. Si no aparece sola, abre el navegador y escribe **`http://192.168.4.1`** (o la dirección IP que muestre la pantalla).
4. Pulsa **"Buscar redes Wi-Fi cercanas"**, elige tu red, escribe la contraseña y pulsa **"Guardar Wi-Fi y reiniciar"**.
5. La radio se reiniciará y se conectará sola a la nueva red.

> Para salir del modo configuración sin guardar cambios, pulsa brevemente **`OK`**.

---

## 6. Panel web (ajustes desde el móvil u ordenador)

Cuando la radio ya está conectada al Wi-Fi de casa, puedes abrir desde cualquier móvil u ordenador en la misma red:

👉 **`http://radio-esp32.local/`**

Desde esta página puedes:
* Ver el estado de la conexión, la emisora actual y la versión.
* Actualizar la lista de emisoras o comprobar si hay actualizaciones.
* Cambiar la red Wi-Fi o reiniciar la radio.

---

## 7. Mantenimiento y resolución de problemas

* **Actualizaciones automáticas:** mientras está en reposo, la radio actualiza la lista de emisoras y comprueba mejoras automáticamente (nunca interrumpe lo que estás escuchando).
* **No suena o se corta una emisora:** espera unos segundos (se reconecta sola automáticamente) o prueba a cambiar de emisora con `◀` / `▶`.
* **Si se bloquea o no responde:** desenchufa la corriente, espera 5 segundos y vuelve a enchufarla.
