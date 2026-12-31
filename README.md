# M8AX NerdMiner Android

Mi NerdMiner En Android: Las 50 Pantallas De Mi CYD Y La Exclusiva
De Simulaciones, 51 En Total, Minando De Verdad Contra La Pool Por
Stratum. Version 10.03.77, Android 8 O Superior.

- Una Sola APK Para Todos Los Moviles: ARM64, ARM32, x86 Y x86_64.
- Servicio En Primer Plano Con Notificacion: Mina Con La Pantalla
  Apagada, En Segundo Plano Y Al Minimizar Al Home.
- Botones Al Tocar La Pantalla: Cambiar De Pantalla, Auto, Ir A
  Pantalla, Config, Expandir/Centrar, Parar/Reanudar, Minimizar,
  Matar App, Donar Con PayPal, M8AX YouTube, Los NFTs De Mi Padre Y
  Abrir Servidor Web.
- En La Pantalla De Noticias, Pincha Una Noticia Y Se Abre Esa
  Noticia En El Navegador.
- Motor SHA2 Por Hardware En ARM64 Si El Movil Lo Tiene, Si No
  NEON x4. En x86 SSE2, AVX2 Y SHA-NI Si La CPU Los Tiene, Y
  Escalar En ARM32. En Mi POCO X3 NFC Me Ha Dado 40-43 MH/s De
  Pico Y En El Mi 9 Lite 29 MH/s. Sostenido Manda El Calor De
  Cada Movil, Como En Todo.
- Wake Lock Y Wifi Lock, Sin Optimizacion De Bateria ( La App Lo
  Pide ). Arranca Al Encender El Movil Si Lo Dejas Marcado En Config.
- Config En La App, Con Ayuda Debajo De Cada Cosa: Wallet, Pool,
  Puerto, Worker, Hilos, Horario, Puerto Web, Telegram Y Parar Por
  Temperatura De Bateria. Hilos: 0 = Automatico, Deja 1 Nucleo
  Libre Para El Movil; -1 = Todos Los Nucleos; Un Numero Positivo
  = Usa Exactamente Esos Hilos, Por Ejemplo 4 = 4 Hilos.
- Todo En SdCard/M8AX-NerdMiner, Visible Sin Root: config.ini ( Si
  Lo Editas A Mano Manda El Fichero ), M8AX-Minero.Log, Telegram Y
  Las Subidas Del Servidor Web. La App Pide El Permiso Una Vez.
  Sin Permiso Guarda En Su Carpeta Y Mina Igual. Si Borras Los
  Datos De La App Y Dejas Tu config.ini En SdCard/M8AX-NerdMiner,
  Al Abrirla Lo Lee Solo Y A Minar, Sin Pedirte Los Datos Otra
  Vez: Solo Tienes Que Dar El Permiso De La Carpeta Si Android
  Te Lo Ha Quitado Al Borrar Los Datos.
- Web Local En El Puerto 8080 Y Telegram Como En El PC, Con Su
  Boton Noche ( Normal, Atenuada Al 25% O Apagada ) Y Su Brillo.
- Calor: En Config, O En El config.ini Con
  parar_temperatura_bateria, Pones A Que Temperatura De Bateria
  Para De Minar. Minimo 46 Grados, Recomendado 50, Y 0 = Nunca
  Para Por Calor. Si Pones Menos De 46, Por Ejemplo 23, Se Queda
  En 46 Y No Para A 23: Reactiva Al Bajar De 45, Y Con Un Limite
  Por Debajo De 45 No Arrancaria Nunca. Si La Bateria Pasa Del
  Limite, Pausa 30 Minutos Como Minimo Y Hasta Bajar De 45, Las
  Dos Cosas, Con Aviso En Pantalla Mientras Dura, Y Luego Sigue
  Solo. Sin Temperaturas Del Movil En Pantallas, Web Ni Telegram,
  Solo Ese Aviso Cuando Esta Pausado Por Calor.
- Toca La Pantalla Para Los Juegos, Flechas Para Cambiar, Auto
  Cada Minuto. Siempre Apaisada, Como Mi Minero.

## Compilar

Necesitas JDK 17 Y El SDK/NDK De Android En
~/workspace/android-toolchain. Mi Clave De Firmar No Va En Este
Codigo, Se Pasa Por Entorno Y Nunca Se Sube A GitHub:

M8AX_KEYSTORE=/ruta/a/mi-clave.keystore M8AX_KS_PASS=... ./build.sh

La APK Sale En build/ Y En ~/workspace/your_files/. Sin La Misma
Clave, Una APK Nueva No Se Instala Encima De La Anterior.
Fecha De Compilacion Fija: 10/11/2026 00:00:00, Como En Mi PC
Y Mis Placas.

## Enlaces

- YouTube: https://youtube.com/m8ax
- Donacion PayPal: https://paypal.me/m8ax
- NFTs De Mi Padre: https://opensea.io/m8ax

Licencia MIT, En El Fichero LICENSE.

Sin Pasta, Sin Gloria.