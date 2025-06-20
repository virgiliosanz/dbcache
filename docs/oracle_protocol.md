## 1. ¿Qué protocolo usa Oracle Database?

Oracle Database utiliza principalmente el protocolo **TNS** (**Transparent Network Substrate**) para la comunicación entre clientes y el servidor de base de datos.

- **Puerto típico**: 1521 (pero puede variar).
- **Protocolo**: TNS sobre TCP/IP (a veces encapsulado en otros protocolos de transporte para conexiones avanzadas).

---

## 2. ¿Cómo funciona TNS?

- El cliente (por ejemplo, SQL\*Plus, Oracle Instant Client, JDBC) conecta al listener de Oracle en el puerto 1521.
- Se realiza un intercambio de mensajes TNS para negociar la sesión, autenticación y parámetros de conexión.
- Las queries SQL **no viajan en texto plano**; están encapsuladas dentro de paquetes binarios TNS.
- El protocolo es **propietario y binario**, la query SQL va dentro de los datos binarios de ciertos paquetes.

---

## 3. ¿Cómo identificar y extraer queries SQL?

Un **proxy TCP simple** (forwarder) solo verá flujos de bytes binarios. Para extraer las queries SQL necesitas:

1. **Parsear el protocolo TNS**: Analizar los paquetes para identificar cuáles contienen sentencias SQL.
2. **Extraer el payload SQL**: Dentro de los paquetes TNS, busca la parte donde viene la sentencia SQL (normalmente en mensajes de tipo "execute" o "parse").
3. **Decodificar los datos**: Las queries suelen estar en texto claro dentro del paquete binario, pero en algunos casos pueden estar en UTF-16 o con algún padding.

**TNS no es abierto**, pero existen implementaciones y desensamblados que ayudan a entenderlo.

---

## 4. Estructura básica de un paquete TNS

- **Cabecera**: Indica tipo de mensaje, longitud, flags, etc.
- **Payload**: Datos (aquí puede estar la sentencia SQL, parámetros, etc.).

Un mensaje relevante es el **TNS Packet Type 6** (Data), que puede contener sentencias SQL.

---

## 5. Recursos útiles

- [Wireshark TNS Dissector](https://github.com/wireshark/wireshark/blob/master/epan/dissectors/packet-tns.c) (¡muy útil! Está en C).
- [TNS Protocol Reference (no oficial)](https://www.protocols.ru/db/tns.htm)
- [Oracle Net Services Administrator's Guide](https://docs.oracle.com/en/database/oracle/oracle-database/19/netag/index.html)
- Herramientas como [nginx_oracle_proxy](https://github.com/0xdea/nginx_oracle_proxy) o [oraclient-proxy](https://github.com/evgeny-leksikov/oraclient-proxy)

---

## 6. ¿Cómo avanzar en C?

- Haz un **proxy TCP** que escuche en el puerto 1521 y reenvíe al listener real.
- Implementa un parser básico de TNS: busca los paquetes de tipo "parse" o "execute".
- Extrae la query del payload (usualmente después de la cabecera TNS, busca fragmentos de texto legible en ASCII o UTF-16).
- Opcional: Usa el código del **dissector de Wireshark** como guía para el parser.

---

### Ejemplo de ciclo básico:

1. Cliente → Proxy → (parsea, busca query) → Servidor
2. Servidor → Proxy → Cliente

---

## 7. Consideraciones

- **No** es posible ver las queries con tcpdump o un proxy TCP simple.
- **Sí** puedes verlas si implementas parsing del protocolo TNS.
- **Referencia clave:** El código fuente del parser TNS de Wireshark es la mejor documentación técnica pública.
- **Precaución:** Algunas queries pueden viajar fragmentadas entre varios paquetes.

---

## Resumen

- Oracle Database usa **TNS** sobre TCP/IP (puerto 1521).
- El protocolo es binario y propietario.
- Las queries SQL van encapsuladas dentro de paquetes TNS.
- Necesitas **parsear TNS** para extraer las queries (usa Wireshark como referencia).
- El flujo es similar al caso de DB2, pero el formato de los paquetes y los offsets donde está la query cambian.

¿Te gustaría ver un ejemplo de código de proxy TCP básico en C, o cómo identificar el paquete de "parse" en TNS?

---
