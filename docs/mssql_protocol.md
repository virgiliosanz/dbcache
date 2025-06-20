## 1. ¿Qué protocolo usa SQL Server?

Microsoft SQL Server utiliza el protocolo **TDS (Tabular Data Stream)** para la comunicación entre cliente y servidor.

- **Puerto típico**: 1433 (puede variar o ser dinámico).
- **Protocolo**: TDS sobre TCP/IP.
- **TDS**: Es un protocolo binario, originalmente de Sybase, ahora propiedad de Microsoft.

---

## 2. ¿Cómo funciona TDS?

- El cliente (SQLCMD, ODBC, JDBC, ADO.NET, herramientas como SSMS) conecta al puerto del SQL Server.
- Se intercambian mensajes TDS para negociar la sesión, autenticación, configuración, etc.
- Las queries SQL **viajan encapsuladas en paquetes TDS**, no en texto plano a nivel TCP.
- El protocolo es **binario**, aunque las sentencias SQL suelen aparecer como texto claro dentro de algunos paquetes.

---

## 3. ¿Cómo identificar y extraer queries SQL?

Un **proxy TCP simple** solo verá un flujo binario. Para extraer queries SQL necesitas:

1. **Parsear el protocolo TDS**: Identificar los paquetes TDS que contienen sentencias SQL.
2. **Extraer el payload SQL**: En los paquetes de tipo "SQL Batch" (tipo 0x01) la query viaja como texto claro UTF-16LE.
3. **Decodificar**: La query suele estar en texto plano dentro del paquete, aunque en UTF-16LE.

### TDS Packet Types relevantes:

- **0x01**: SQL Batch (el más común, aquí viaja la query en texto).
- **0x03**: RPC Request (llamadas a procedimientos almacenados).
- Existen otros tipos para login, respuesta, etc.

---

## 4. Recursos útiles

- [Tabular Data Stream (TDS) Protocol Specification - Microsoft Docs](https://learn.microsoft.com/en-us/openspecs/sql_server_protocols/ms-tds/)
- [Wireshark TDS Dissector (en C)](https://github.com/wireshark/wireshark/blob/master/epan/dissectors/packet-tds.c)
- [FreeTDS (implementación libre en C)](https://www.freetds.org/) – muy útil para entender el parsing.
- [TDS protocol on Wikipedia](https://en.wikipedia.org/wiki/Tabular_Data_Stream)

---

## 5. ¿Cómo avanzar en C?

- Haz un **proxy TCP** que escuche en el puerto 1433 y reenvíe al SQL Server real.
- Implementa un parser básico de TDS: identifica los paquetes de tipo **SQL Batch** (0x01).
- Extrae la query del payload, decodifica en UTF-16LE a texto legible.
- Puedes usar el código de **FreeTDS** o el **dissector de Wireshark** como referencia para el parser.

---

### Ejemplo de ciclo básico:

1. Cliente → Proxy → (parsea, busca query) → Servidor
2. Servidor → Proxy → Cliente

---

## 6. Consideraciones

- Un simple tcpdump o proxy TCP no es suficiente para ver las queries.
- Es fácil extraer la query de un paquete SQL Batch, ya que va en UTF-16LE y suele ser legible.
- Otras operaciones, como procedimientos almacenados o parametrizados, pueden requerir parsing adicional.

---

## Resumen

- **Protocolo:** TDS sobre TCP (puerto 1433).
- **Las queries** viajan en paquetes de tipo SQL Batch como texto UTF-16LE.
- **Necesitas** parsear TDS para extraer las queries (usa FreeTDS/Wireshark como referencia).
- **El flujo** es similar a DB2 (DRDA) y Oracle (TNS), pero más sencillo para SQL Batch.
