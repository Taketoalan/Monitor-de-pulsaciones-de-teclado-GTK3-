# Monitor de pulsaciones de teclado (GTK3)

Aplicación en C con interfaz GTK3 que muestra en pantalla las teclas que
pulsas y genera un archivo de log con cada evento.

Captura de Ventana Principal de la Aplicación![img1](/img1.png)
Captura de Ventana Principal de la Aplicación en Ejecución![img2](data/img2.png)

> **Alcance:** solo captura las teclas mientras **esta ventana tiene el foco**.
> No es un keylogger global: no lee pulsaciones de otras aplicaciones ni
> funciona en segundo plano.

## Requisitos

- GCC
- GTK3 y sus cabeceras de desarrollo

En Ubuntu/Debian:

```bash
sudo apt install build-essential libgtk-3-dev
```

## Compilar y ejecutar

```bash
make
./pulsaciones-teclado
```

Opcionalmente puedes indicar la ruta del archivo de log:

```bash
./pulsaciones-teclado /ruta/a/mi-registro.log
```

Por defecto se escribe en `pulsaciones.log` (en el directorio actual, en modo
append).

## Uso

1. Abre la aplicación.
2. Escribe en la caja de texto o pulsa cualquier tecla con la ventana activa.
3. La tecla pulsada aparece en grande, con su `keyval`, `keycode`, carácter
   Unicode y modificadores.
4. El historial se muestra en la parte inferior y se guarda en el log.
5. La casilla **Guardar en archivo** pausa o reanuda la escritura del log sin
   dejar de mostrar las teclas en pantalla.
6. **Limpiar vista** vacía el historial y reinicia el contador (no borra el
   archivo de log).

## Formato del log

Cada línea tiene este aspecto:

```
2026-12-04 12:34:56.123  key=a          keyval=0x0061 code=38 mods=Mayús text="A"
2026-12-04 12:34:56.456  key=Return     keyval=0xFF0D code=36 mods=— text="\r"
2026-12-04 12:34:56.789  key=Control_L  keyval=0xFFE3 code=37 mods=— text=""
```

Campos:

- **fecha/hora** con milisegundos
- **key**: nombre X11/GDK de la tecla
- **keyval**: código lógico de la tecla (hex)
- **code**: keycode físico del teclado
- **mods**: modificadores activos (Mayús, Ctrl, Alt, Super, BloqMayús...)
- **text**: carácter Unicode resultante, escapado (`\n`, `\t`, `\uXXXX`)

Las sesiones nuevas se añaden al mismo archivo con una línea de cabecera:

```
# ---- Sesión iniciada 2026-12-04 12:34:50.000 ----
```

## Estructura

```
main.c      código fuente
Makefile    compilación
```

## Notas

- Las repeticiones por mantener pulsada una tecla se registran como eventos
  independientes.
- El historial de la ventana se limita a 2000 líneas para no consumir memoria;
  el archivo de log conserva todo.
- Si el archivo no se puede abrir (permisos, directorio inexistente), la
  aplicación lo indica en la barra de estado y desactiva el guardado.
