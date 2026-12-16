# Personalización: qué hacen los demás y qué hace Loom

Investigación para la v1.8.0 (issues #50, #53 y #54). Compara la personalización de la pantalla de
bloqueo y del escritorio de Xiaomi HyperOS, Samsung One UI, iOS y Pixel con la de Loom. Termina con lo
que falta, ordenado por valor.

## Qué ofrecen los demás

| Función | HyperOS | One UI | iOS | Pixel |
| --- | --- | --- | --- | --- |
| Reloj detrás del sujeto del fondo | Sí, en el estilo «Revista» (no en «Clásico») | Con Good Lock (LockStar), difícil de ajustar; en One UI 8 los números rodean el objeto central | Sí, el reloj se adapta al fondo | No |
| Estilos de reloj | Clásico, Rombo y Revista | Varios, con fuente y color | Varias fuentes y pesos | Varios, con tamaño automático |
| Color del reloj | Libre, también firma, dibujos y fondo | Libre | Libre o del fondo | Del fondo (Material You) |
| Tamaño y posición | Pellizcar y arrastrar | Fijo por estilo | Fijo | Fijo |
| Filtros del fondo | Sí, pero no a la vez que la profundidad | Sí | Sí | No |

Cosas que se repiten en todos: color tomado del fondo, varios tipos de letra y pocos pasos para
cambiarlo todo.

## Qué tiene Loom después de la v1.8.0

- **Reloj con profundidad (#50):**
  - Lo cercano del fondo (montañas, árboles, personas, animales) tapa parte de los números; la fecha
    queda siempre encima.
  - La IA (Depth Anything V2) corre en el propio PC y es opcional: sin ella, Loom separa el cielo del
    paisaje.
  - Dónde se coloca el reloj lo elige Loom solo («Colocar el reloj en el cielo»), o el usuario lo
    arrastra y le cambia el tamaño.
  - Cuánto puede tapar: 15, 30 o 50 %.
- **Estilos HyperOS:** gigante, apilado (horas rellenas sobre minutos con contorno) y contorno.
- **Color del reloj (#54):** dos tonos del tema, blanco o el acento. El tema sale del fondo de pantalla
  (Material You) o de un color fijo.
- **Números del reloj (#54):** condensados (HyperOS), finos (iOS) o redondos (One UI). Todos usan fuentes
  que ya trae Windows.
- **Asistente de bienvenida (#53):** al instalar, el usuario elige un estilo completo y lo ve aplicado
  al momento:
  - Material 3 Expressive (como illogical-impulse);
  - macOS / iOS Glass;
  - Windows Glass (dock arriba, barra con música abajo);
  - Minimalista.

  Luego elige tema y colores, y los extras.
- **Lo que ya había:**
  - 10 estilos de reloj más;
  - esquemas Material (tonal, vibrante, fidelidad…) y contraste;
  - fuente de toda la interfaz;
  - transparencia;
  - estilos de barra (continua, flotante, islas);
  - tamaño y zoom del dock;
  - logo del Inicio;
  - efectos de ventanas;
  - temas de temporada;
  - stickers;
  - sonidos de notificación.

**En qué Loom va más allá:** profundidad sin necesidad de un sujeto claro (paisajes completos),
colocación automática, y profundidad y color del fondo a la vez (HyperOS obliga a elegir entre
profundidad y filtros).

## Ideas siguientes (ordenadas por valor)

1. **Fondo y reloj por escritorio virtual:** cada escritorio con su fondo y su reloj.
2. **Filtros del fondo** (desenfoque, viñeta, duotono con el acento) que se puedan usar junto con la
   profundidad.
3. ~~**Más fuentes para el reloj**~~ (hecho en v1.9.0, #64): Google Sans Flex, Doto, Playfair
   Display, Audiowide, Syne y Space Grotesk, además de las 3 de Windows.
4. ~~**Paralaje con la profundidad**~~ (hecho en v1.9.0, #65): el reloj se mueve con el ratón y el
   paisaje de delante se queda quieto. Pendiente: animar también el fondo, como los fondos
   «3D» de HyperOS.
5. ~~**Formas de iconos del dock**~~ (hecho en v1.9.0, #63): círculo, squircle o cuadrado
   redondeado, sobre una placa tonal (blanca en macOS).
6. ~~**Perfiles guardados**~~ (hecho en v1.9.0, #62): archivos `.loomprofile` para exportar e
   importar toda la apariencia y los widgets.

## Fuentes

- Xiaomi Community, presentación de la personalización de la pantalla de bloqueo de HyperOS:
  <https://new.c.mi.com/global/post/674731>
- Ximitime, diseños de pantalla de bloqueo de HyperOS: <https://ximitime.com/3-hyperos-lock-screen-setups-to-make-your-xiaomi-devices-feel-high-end-81883/>
- PhoneArena, el truco de la pantalla de bloqueo de One UI 8: <https://www.phonearena.com/news/one-ui-8-new-lock-screen-trick-might-look-familiar_id171758>
- Comunidad Samsung, petición de efecto de profundidad: <https://us.community.samsung.com/t5/Suggestions/Depth-effect-lock-screen-options/td-p/3434419>
- Depth Anything V2 (Apache-2.0, modelo Small): <https://huggingface.co/onnx-community/depth-anything-v2-small>
