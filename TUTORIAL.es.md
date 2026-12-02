# Tutorial: tu primer librojuego con eVenture Studio

*[English](TUTORIAL.md) · Castellano*

Este tutorial te enseña a crear **La casa de la colina**, una aventura muy corta en una casa
encantada, desde un libro vacío hasta un archivo que puedes jugar en la consola. Lleva una media
hora y recorre todo el creador, eVenture Studio: páginas y opciones, una introducción, objetos,
finales, una pantalla de victoria propia con su sonido, una página especial que se desbloquea y
una imagen.

El libro terminado está en [`examples/La casa de colina.cyoa`](examples/) . Ábrelo en el eVenture Studio cuando quieras comparar.

![eVenture Studio con el libro terminado](docs/images/studio.png)

## La historia

Tus amigos te han retado a que harías sonar la vieja campana de plata del desván de la casa encantada. Pero el desván está cerrado: la llave está en el sótano, y el sótano está a oscuras, así que antes necesitas la linterna del jardín. El pozo del jardín y la escalera oscura del sótano son mortales, y como extra un diario en el dormitorio cuenta la historia del fantasma.

| Nodo | Página | Lleva a |
|---|---|---|
| `intro` | Introducción (página especial) | 1 |
| 1 | La verja (con una imagen) | 2 puerta principal, 3 jardín |
| 2 | El vestíbulo | 5 escalera, 4 sótano *(requiere la linterna)*, 7 sótano a oscuras *(sin ella)* |
| 3 | El jardín: encuentras una linterna | 6 el pozo, 2 puerta de atrás |
| 4 | El sótano: encuentras la llave del desván | 2 |
| 5 | El rellano | 8 desván *(requiere la llave)*, 9 dormitorio, 2 |
| 6 | El pozo | muerte |
| 7 | La escalera oscura | muerte |
| 8 | El desván: haces sonar la campana | victoria |
| 9 | El dormitorio: encuentras el diario | 5 |
| `diary` | Diario de Margaret (página especial, se desbloquea en 9) | — |
| `victory` | La pantalla de victoria (un evento): una campana, un sonido | — |

## 1. Abre eVenture Studio y crea el libro

Ejecuta **eVenture Studio** (`eventure-studio`, ver el [README](README.md#getting-it)) o abre su
página web (`studio/` en el sitio del proyecto). Se abre vacío. Para tenerlo en castellano:
**Options › Interface Language › Español** (desde entonces, **Opciones › Idioma de la
interfaz**). Elige **Archivo › Nuevo libro…** (Ctrl+N) y rellena:

- **Título:** `La casa de la colina`
- **Autor:** tu nombre
- **Idioma:** Español. Es el idioma de las etiquetas que el propio libro lleva escritas, como
  «Continuar...».
- **Primer nodo:** Muy **importante** que lo cambies a `intro`.

Pulsa OK y elige dónde guardarlo, por ejemplo `books_raw/La casa de la colina.cyoa` (en la
página web el libro se guarda en el navegador mientras trabajas, y cada vez que guardas se
descarga). El libro se abre en su único nodo, `intro`.

La ventana tiene la **consola** a la izquierda: la página exactamente como la muestra NekoReader.
Debajo están el recorrido y el **árbol de decisiones**. A la derecha está el **editor del nodo**.
Todo lo que escribes en el editor aparece al momento en la consola.

La consola tiene su propio idioma, el de NekoReader en la consola: **Opciones › Idioma de la
consola** pone en castellano sus textos («Volver a empezar», «¡Victoria!», «Has muerto»).

## 2. La introducción

La introducción es una *página especial*: el lector la ve primero, y puede volver a leerla en
cualquier momento desde el índice (B o START en la consola).

En el editor:

1. Elige **Página especial** (encima del texto) y escribe `Introducción` en su **Título**.
2. Escribe el texto:

   > Todo el pueblo conoce la casa del final de la colina. Nadie vive en ella desde hace cuarenta años y, sin embargo, algunas noches una lucecita se mueve tras la ventana del desván.
   >
   > Esta noche has hecho una apuesta con tus amigos: entrarás, buscarás la vieja campana de plata que cuelga en el desván y la harás sonar desde la ventana, para que la oiga todo el pueblo.
   >
   > Tus amigos esperan al pie del camino. Es casi medianoche.

   Cada línea es un párrafo; deja una línea vacía entre ellos, como aquí.

## 3. La primera página y su primera opción

Ahora crea la página 1 y enlaza la introducción con ella de una vez. **Clic derecho en `intro`
en el árbol › Crear nodo enlazado desde § intro…**:

- **Nodo:** el creador propone `1`. Déjalo.
- **Opción en § intro:** `Empezar`
- **Texto:** puedes escribir aquí el texto de la página o hacerlo después en el editor. Usa este:

  > La verja chirría sobre sus goznes oxidados cuando la empujas. La casa se inclina sobre ti, oscura y silenciosa, con las ventanas como ojos vacíos.
  >
  > La puerta principal está entreabierta. Un sendero estrecho rodea también la casa hasta el jardín.
  >
  > ¿Qué vas a hacer?

Pulsa OK. El nodo 1 aparece en el árbol, enlazado desde `intro`, y se abre en el editor y en la
consola. La introducción ya tiene su opción **Empezar**.

Todos los nodos nuevos se crean así. El creador propone el siguiente número de página libre, y si
dejas vacío el texto de la opción escribe «Continuar...».

<img width="567" height="178" alt="imagen" src="https://github.com/user-attachments/assets/c4f23d18-dd67-407e-a2ed-fcac1864e47a" />


## 4. Bifurcación: la puerta principal y el jardín

La página 1 tiene dos opciones. Haz clic derecho en **1** en el árbol y crea dos nodos
enlazados, uno detrás de otro:

| Nodo | Opción en § 1 | Texto |
|---|---|---|
| 2 | `Entrar por la puerta principal` | Entras en un vestíbulo cubierto de polvo. Una gran escalera sube hacia la oscuridad y, desde un retrato sobre la chimenea, te observa una niña pálida con una llave colgada del cuello.<br><br>Junto a la escalera, una puertecita baja al sótano. |
| 3 | `Rodear la casa hasta el jardín` | El jardín es una maraña de zarzas. En un viejo cobertizo encuentras una linterna a la que aún le queda algo de aceite, y la enciendes con dedos temblorosos.<br><br>En medio del jardín hay un pozo de piedra. Desde muy dentro, alguien susurra tu nombre. |

Tras cada uno, el nodo nuevo se abre en el editor. Vuelve a hacer clic derecho en **1** para el
segundo.

<img width="1280" height="516" alt="imagen" src="https://github.com/user-attachments/assets/706e92ab-885a-4cdc-944a-d6e33d892ef1" />

## 5. El vestíbulo: dos caminos hacia abajo y uno hacia arriba

Desde **2**, crea dos nodos enlazados más:

| Nodo | Opción en § 2 | Texto |
|---|---|---|
| 4 | `Bajar al sótano con la linterna` | A la luz de la linterna, el sótano está lleno de juguetes rotos. Sentada en una caja hay una niña con un vestido antiguo: la niña del retrato. No te mira. Solo señala una muñeca de trapo a tus pies.<br><br>Dentro de la muñeca encuentras una pequeña llave de hierro. Cuando vuelves a levantar la vista, la niña ya no está. |
| 5 | `Subir la escalera` | La escalera cruje a cada paso. En el rellano, una escalerilla sube hasta una trampilla del techo, cerrada con un pesado candado. Al fondo del pasillo, la puerta de un dormitorio está abierta. |

Vuelve a abrir **2**: haz clic en él en el árbol. En su tabla de **Opciones**, haz clic en el
número de la fila `Subir la escalera` para seleccionarla y pulsa **▲** para que sea la primera
opción. La consola muestra las opciones en el orden de la tabla.

## 6. El jardín: el pozo, y una opción a una página que ya existe

Abre **3**. Su pozo es mortal. Clic derecho en **3** › **Crear nodo enlazado desde § 3…**:

| Nodo | Opción en § 3 | Texto |
|---|---|---|
| 6 | `Asomarte al pozo` | Te asomas y un susurro se calla. Dos manos frías salen del agua oscura, te cogen suavemente de las muñecas y tiran.<br><br>El pueblo nunca oirá la campana... |

El jardín tiene además una puerta de atrás al vestíbulo, que ya existe. Un nodo enlazado crearía
una página nueva, así que añade esta opción a mano. Con **3** en el editor, pulsa **+** bajo la
tabla de Opciones y escribe en las celdas de la fila nueva:

- **Texto de la opción:** `Entrar por la puerta de atrás`
- **Destino:** `2`

Un destino que no existe se pone en rojo, con un aviso bajo el editor.

<img width="746" height="251" alt="imagen" src="https://github.com/user-attachments/assets/6bf362eb-b169-4e3b-ace9-b3ea2aa38843" />

## 7. Objetos: la linterna

En el jardín encuentras la linterna. Con **3** en el editor, elige **dar objeto** en la **▼**
junto a **Evento** (el campo pondrá `give` que es el comando interno), y escribe `linterna` en el campo **Objeto** que aparece.

Desde ahora, todo lector que salga del jardín lleva una linterna: la consola muestra «Has
conseguido: linterna», con una notita que sube. Como pasa al salir, las opciones del propio
jardín no pueden requerir la linterna; las de después, sí.

Después haz que el sótano la requiera. Abre **2**:

1. Clic derecho en **2** › **Crear nodo enlazado desde § 2…** para la escalera a oscuras:

   | Nodo | Opción en § 2 | Texto |
   |---|---|---|
   | 7 | `Bajar al sótano a oscuras` | Bajas a tientas los escalones en la oscuridad más completa. Falta un escalón. Caes, y la puerta del sótano se cierra de golpe sobre ti.<br><br>En algún lugar de la oscuridad, una niña empieza a reírse. |

2. En la tabla de Opciones del nodo 2, rellena la columna **Requiere**:
   - `Bajar al sótano con la linterna` requiere `linterna`.
   - `Bajar al sótano a oscuras` requiere `!linterna`. El `!` significa «*no* tenerla».

Ahora la consola solo deja elegir una de las dos opciones del sótano; la otra aparece atenuada y
no se puede seleccionar. Lo verás en el paso 14.

## 8. El sótano y la llave

Abre **4**:

- **Evento:** `give`, **Objeto:** `llave del desván`
- Su única opción vuelve arriba, a una página que existe: pulsa **+** y escribe
  `Volver a subir al vestíbulo` con destino `2`.

## 9. El rellano: una trampilla cerrada

Abre **5** y crea dos nodos enlazados desde él:

| Nodo | Opción en § 5 | Texto |
|---|---|---|
| 8 | `Abrir el candado con la llave de hierro` | El candado se abre y subes al desván. La luz de la luna brilla sobre una campana de plata que cuelga de una viga. La llevas hasta la ventana y la haces sonar con todas tus fuerzas.<br><br>Abajo, en el camino, tus amigos lo celebran. Y a tu espalda, muy bajito, una voz de niña dice: «Gracias. Ahora ya puedo descansar». |
| 9 | `Entrar en el dormitorio` | El dormitorio está exactamente como hace cuarenta años. Sobre la almohada hay un diario con una cinta descolorida. Te lo guardas en el bolsillo para leerlo más tarde. Ahora puedes abrirlo cuando quieras desde el índice (B). |

De vuelta en **5**:

- añade la opción `Volver a bajar al vestíbulo` con destino `2`;
- pon en **Requiere** de `Abrir el candado con la llave de hierro` el objeto `llave del desván`.

Abre **9** y añade su camino de vuelta: `Volver al rellano`, destino `5`.

**Los objetos**, en resumen, son bastante sencillos:

- **Evento** `give` con un **Objeto**: al salir de la página, el jugador lo tiene (`linterna`,
  o varios: `cuerda, lámpara`). Una partida los conserva hasta que termina la partida.
- **Evento** `take` (**quitar objeto** en la lista) con un **Objeto**: al salir de la página, la aventura lo pierde, si lo tiene. Una vela que se apaga, una llave que se rompe en la cerradura: «Has perdido: vela», con una notita que baja. Si no lo tiene, no sale nada.
- **Requiere** en una opción: aparece atenuada, y no se puede elegir, hasta que la aventura tiene
  todos los objetos de la lista. `!linterna` requiere *no* tenerla, así que dos opciones pueden
  partir la historia en dos: una para el lector con linterna y otra para el que no la tiene.
- Una opción puede requerir varios objetos (`llave del desván, linterna`); los nombres tienen que
  coincidir exactamente.
- Si una opción requiere un objeto que ninguna página da, el editor te avisa: esa opción nunca
  se abriría.
- La consola lista los objetos que lleva el lector en el índice (B o START): «Llevas: linterna,
  llave del desván».

## 10. Los finales

Una página sin opciones es un final; NekoReader ofrece ahí «Volver a empezar». Para que salga la
pantalla de muerte o de victoria, pon el **Evento** de la página:

- **6** y **7**: Evento `death`
- **8**: Evento `victory`

Los nombres de los comandos internos no se traducen al seleccionarlos veras: `death` para perder y `victory` la victoria. En el árbol de nodos de la parte inferior, los finales de muerte se ponen en rojo y las victorias en verde.

## 11. Tu propia pantalla de victoria

Las pantallas de victoria y de muerte también son eventos, ya incluidos: una imagen, un título,
una línea de texto y la puntuación de la partida. El libro puede tener las suyas: un nodo de tipo **Evento** con el
nombre de la pantalla que sustituye. La nuestra muestra la campana de plata.

Clic derecho en una **zona vacía del árbol** › **Nuevo nodo aquí…**, llámalo `victory` y pulsa
OK. En el editor:

1. Elige **Evento** (encima del texto). El nodo pasa a la columna *especiales / eventos* del
   árbol.
2. **Texto:** `La campana de plata resuena sobre Hollow Lane.` Es la línea corta bajo el título.
3. **Título:** déjalo vacío para conservar «¡Victoria!», o escribe el tuyo.
4. **Resultado:** déjalo en *ninguno*: un nodo llamado `victory` ya es una victoria. (Un evento
   nuevo con otro nombre sí lo necesita, ver más abajo.)
5. **Puntos:** `200`. Una victoria vale 100 puntos si no dices otra cosa; cada decisión de la
   partida suma 10 más.
6. La imagen. El dibujo de un evento tiene un lienzo propio, de **240 × 160**:
   - **A partir de una imagen tuya:** pulsa **Imagen: Desde archivo…** (o **Pegar**, o suelta el
     archivo en la ventana). Art Studio se abre con el lienzo de evento: arrastra el recuadro de
     recorte sobre la campana, mueve los deslizadores y pulsa **Usar en el nodo victory**. Si ya
     tiene un dibujo, ofrece también **Añadir al nodo victory**: un evento con varios dibujos
     muestra uno al azar.
   - **La campana del ejemplo**, dibujada a mano: copia el `cmd` del `art` del nodo `victory` del
     archivo de ejemplo en el campo **Dibujo vectorial**.

```
C1 R20,12,200,10 T2 F120,17 C1 M120,22 L120,34 T1 P108,34,132,34,138,44,142,70,146,92,156,104,84,104,94,92,98,70,102,44 C1 M108,34 L132,34 L138,44 L142,70 L146,92 L156,104 L84,104 L94,92 L98,70 L102,44 L108,34 M78,104 L162,104 T0 E120,113,6,6 F120,113 C2 M66,60 L58,72 L66,84 M54,52 L44,72 L54,92 M174,60 L182,72 L174,84 M186,52 L196,72 L186,92 D30,44 D212,40 D36,132 D204,128 D60,140 D184,144
```

Ahora toda página cuyo Evento es `victory` (la página 8) termina en esta pantalla.

- **La muerte funciona igual:** un nodo llamado `death`, de tipo Evento, sustituye la pantalla de
  muerte de las páginas 6 y 7. Y lo mismo `give` y `take`: un nodo `give` con el dibujo de una
  bolsa y el título `Encuentras:` cambia la pantalla de todos los objetos («Encuentras: linterna»).

## 12. Un sonido para ella

La consola reproduce un sonido con cada pantalla. Si no tiene uno propio, un evento suena con el
sonido incorporado de su resultado. En el nodo `victory`, pulsa **+ Nota** tres veces y escribe:

| Hz inicial | Hz final | ms |
|---|---|---|
| `1047` | `0` | `180` |
| `784` | `0` | `180` |
| `1047` | `523` | `900` |

Cada nota es una altura (en hercios) que dura sus milisegundos; un Hz final distinto de `0` hace
un *glissando* hasta él. Aquí: dos notas cortas y luego una larga que cae como una campana que se
apaga. Un sonido puede tener hasta 16 notas. **Reproducir** te deja oírlo; **x** quita una nota.
(**Opciones › Sonido** activa o desactiva los sonidos del creador; la consola tiene la misma
opción.)


### Personalizar un objeto (concepto avanzado)

Abre **3** y pulsa **Pantalla propia…**, junto al campo
  **Objeto**. Studio crea el nodo `give_linterna` (de tipo Evento, **Para:** *dar objeto*,
  **Objeto:** `linterna`) y lo abre: ponle el título `¡Una linterna!`, un dibujo y un sonido, como
  a la victoria. Desde entonces, la linterna sale con su pantalla, y los demás objetos con la de
  `give` o la de siempre. Si el objeto ya tiene su pantalla, el botón te lleva a ella.

### Otros eventos personalizados
**Una pantalla nueva, solo tuya:** dale al evento otro nombre, por ejemplo `ahogado`, pon su **Resultado** en *muerte* (para que cuente como un final de muerte) y escribe `ahogado` como **Evento** de la página 6. Así cada final puede tener su propia pantalla personalizada.

## 13. Una página especial que se desbloquea: el diario

Clic derecho en una **zona vacía del árbol de nodos** › **Nuevo nodo aquí…**:

- **Nodo:** `diary`
- **Texto:**

  > 12 de octubre. Papá dice que la campana del desván es solo para los barcos y que nunca debo tocarla. Pero Tom me quitó la llave de hierro y la escondió en mi muñeca, y la muñeca está en el sótano, y el sótano está tan oscuro.
  >
  > Si alguien encuentra algún día mi llave, que toque la campana por mí, por favor. Así todos sabrán que sigo aquí.

En el editor:

- elige **Página especial**, con el título `Diario de Margaret`;
- escribe `9` en **Desbloqueada por**.

El diario no aparece en el índice hasta que el lector llega al dormitorio. Una página especial no
necesita opciones: NekoReader añade «Volver a la historia» por sí solo.

## 14. Juégalo

Haz clic en la consola y usa el teclado:

| Tecla | Botón de la consola |
|---|---|
| Flechas | Cruceta |
| X | A (elegir) |
| Z | B (índice) |
| Intro | START |

Juega todos los caminos:

- **Al vestíbulo sin la linterna.** «Bajar al sótano con la linterna» está atenuada, y la cruceta
  se la salta.
- **Primero por el jardín.** Al salir de él, la consola muestra «Has conseguido: linterna». La
  línea bajo la consola dice ahora *objetos: linterna*, el índice (B) dice *Llevas: linterna*, y
  la atenuada es la otra opción del sótano.
- **Escalera arriba sin la llave.** La opción del candado está atenuada.
- **Al dormitorio.** Pulsa B: el *Diario de Margaret* ya está en el índice.
- **Al pozo, y escalera oscura abajo.** Las dos terminan en la pantalla de muerte; la de victoria
  necesita la llave.
- **Al desván.** La página 8 termina en tu pantalla de victoria: la campana, su línea y su sonido.

Dos herramientas ayudan mientras pruebas:

- El **recorrido** bajo la consola lista las páginas por las que has pasado. Haz clic en una para
  volver allí, con los objetos que tenías en ese momento. **Reiniciar** empieza una partida
  nueva en la página 1; la introducción sigue en el índice.
- El **árbol** muestra al final, con borde discontinuo, las páginas a las que no lleva ninguna
  opción. En este libro todas las páginas de la historia se alcanzan; las páginas especiales
  están en una columna aparte.

## 15. Una imagen para la verja

La consola dibuja las imágenes como pequeños **dibujos vectoriales**. Art Studio crea uno a
partir de cualquier imagen.

1. Abre **1** y pulsa **Imagen: Desde archivo…** en el editor. También puedes soltar un archivo
   de imagen en la ventana, o copiar una imagen y pulsar **Pegar**.
2. Studio pregunta *¿Dónde va la imagen?* Elige **En esta página (§ 1), con su pie**.
3. Art Studio se abre con la imagen a la izquierda y el dibujo a la derecha, en el tema que
   elijas. Arrastra el recuadro de recorte sobre la parte que quieras (una esquina cambia su
   tamaño; Mayús + un lado lo aplasta o lo estira; un doble clic le devuelve la forma del lienzo),
   mueve *Gamma* (grises más oscuros), *Desenfoque* (sombreado más suave) y *Bytes* (el tamaño
   del dibujo) hasta que quede bien, y pulsa **Usar en el nodo 1**.
4. Escribe el **Pie de imagen:** `La casa del final de Hollow Lane`.

El dibujo guarda los ajustes con los que se hizo: **Editar dibujo en Art Studio…** lo vuelve a
abrir tal como lo dejaste.

![La verja en la consola, tema Sepia](docs/images/console.png)

El libro de ejemplo usa una casa dibujada a mano. Para usarla sin una imagen, copia la cadena de
comandos `art` del nodo 1 del archivo de ejemplo en el campo **Dibujo vectorial**.

Una imagen también puede ser una *lámina*: una página con su imagen, mostrada dentro del texto de
otra página. Elige **Como lámina en § 1** en el diálogo *¿Dónde va la imagen?*: Studio crea un
nodo para ella (`1a`) y añade `<img:1a>` al final del texto de la página 1; mueve esa etiqueta a
la línea donde deba aparecer la imagen. *Dentro del texto (más pequeña)* escribe
`<img:1a flow>` en su lugar. **Insertar lámina…**, encima del texto, coloca una imagen que ya
está en el libro.

## 16. Guárdalo y cópialo a la consola

Pulsa **Ctrl+S**. Studio escribe el libro, con los metadatos del formato, y guarda una vez por
sesión un `.bak` de la versión anterior. Las imágenes que has añadido se escriben ahora, en
`La casa de Hollow Lane_img/` junto al libro. En la página web, guardar descarga el libro.

Para leerlo en la consola, copia el archivo `.cyoa` a `Media/Books/` en la tarjeta SD y ábrelo
desde la pestaña **eVenture** de NekoReader.

## Y después

- **Opciones** cambia el tema, la fuente, el tamaño del texto y el interlineado de la consola.
  Prueba un tema oscuro para las imágenes.
- **Archivo › Abrir…** abre cualquier `.cyoa`, también los libros convertidos desde escaneos con
  `cyoa_converter.py` (ver el [README](README.md)).
- Los avisos del editor, en rojo, te informan de destinos que no existen, opciones sin texto,
  objetos que ninguna página da y pies de imagen demasiado largos para una línea.
- El formato `.cyoa` completo está en [FORMAT.md](FORMAT.md) (en inglés).
