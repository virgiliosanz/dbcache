## 1. ¿Qué es DB2 y su protocolo de comunicación?

IBM Db2 es una base de datos relacional. Su comunicación cliente-servidor se realiza típicamente sobre TCP/IP usando un protocolo propietario llamado **DRDA** (Distributed Relational Database Architecture).

- **Puerto típico**: 50000 (puede variar).
- **Protocolo**: DRDA sobre TCP.
- **No es texto plano**: El protocolo es binario, no SQL de texto plano.

## 2. ¿Cómo funciona el protocolo?

- El **cliente** (por ejemplo, un driver JDBC, ODBC o herramienta como `db2cli`) se conecta al puerto de Db2 vía TCP.
- Se intercambian mensajes DRDA, que son estructuras binarios empaquetadas (con cabeceras, longitudes, tipos, etc.).
- Las consultas (queries) SQL viajan **dentro** de estos paquetes, no como líneas de texto separadas.
- La autenticación, configuración de sesión, preparación de sentencias, ejecución, etc., todo va encapsulado en mensajes DRDA.

## 3. ¿Qué necesitas para un proxy TCP para detectar queries?

Un proxy TCP simple puede interceptar el flujo de bytes, pero **NO verás las queries en texto plano**. Para extraer las queries necesitas:

1. **Parsear el protocolo DRDA**: Entender los paquetes y extraer los campos donde viajan las queries.
2. **Opcionalmente, decodificar datos**: Algunos campos pueden estar codificados o comprimidos, dependiendo de la configuración.

### Estructura básica de un paquete DRDA

- **Cabecera**: Identifica tipo de paquete, longitud, etc.
- **Payload**: Datos (pueden incluir SQL en partes específicas).

Un ejemplo de mensaje relevante: **EXCSQLSET** (`Execute SQL Statement`): aquí viene la query SQL embebida.

## 4. Recursos útiles

- [DRDA Protocol Reference](https://www.ibm.com/docs/en/db2-for-zos/12?topic=architecture-drda-protocol)
- [Db2 DRDA Message Reference (PDF)](http://publib.boulder.ibm.com/epubs/pdf/dsnapd00.pdf)
- [Wireshark DRDA dissector](https://gitlab.com/wireshark/wireshark/-/blob/master/epan/dissectors/packet-drda.c): Puedes ver cómo Wireshark implementa el parser.

## 5. ¿Cómo avanzar en C?

- Haz un **proxy TCP** que se ponga entre el cliente y el servidor (escucha en un puerto, reenvía al real).
- Implementa un parser básico de DRDA: busca los paquetes que contienen sentencias SQL.
- Extrae la query del payload (normalmente después de identificar el tipo de mensaje).

### Ejemplo ultra-resumido del ciclo:

1. Cliente → Proxy → (parsea, extrae query) → Servidor
2. Servidor → Proxy → Cliente

### Ejemplo de open source útil:

- [Wireshark DRDA Dissector](https://github.com/wireshark/wireshark/blob/master/epan/dissectors/packet-drda.c): Es en C y tiene el análisis del flujo DRDA.

---

## Resumen

- **No** es posible ver las queries con un simple tcpdump o proxy TCP.
- **Sí** puedes verlas si implementas un parser DRDA.
- **Referencia**: Usa el código fuente de Wireshark como base.
- **En C**: Copia la lógica del parser de Wireshark, implementa tu proxy TCP, y extrae las queries de los paquetes identificados como sentencias SQL.

## Otros productos que usan DRDA

Además de IBM Db2, las siguientes bases de datos y productos utilizan el protocolo **DRDA (Distributed Relational Database Architecture)** para la comunicación cliente-servidor:

### 1. **Informix**

- IBM Informix, desde que fue adquirida por IBM, soporta DRDA para interoperabilidad con otros productos IBM y para acceso cliente-servidor.

### 2. **Derby (Apache Derby / Java DB)**

- Apache Derby, también conocido como Java DB (la base de datos embebida de Java), implementa soporte para DRDA. Esto le permite ser accedido mediante clientes que implementen el protocolo DRDA, como clientes de Db2.

### 3. **IBM Data Server Client/Driver (antes DB2 Client)**

- Son clientes oficiales que pueden conectarse, usando DRDA, a servidores Db2, Informix (en modo DRDA), y Derby (cuando está habilitado DRDA).

### 4. **Otros productos IBM**

- **IBM i (antes AS/400)**: El sistema de bases de datos integrado (DB2 for i) soporta DRDA.
- **IBM z/OS**: Las plataformas mainframe de IBM utilizan DRDA para su versión de Db2 (DB2 for z/OS).

### 5. **Motores compatibles o embebidos**

- Algunos productos de integración de datos, gateways, y middlewares de IBM pueden actuar como servidores DRDA para interoperar con herramientas que hablan este protocolo.
