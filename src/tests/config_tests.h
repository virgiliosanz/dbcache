#pragma once

typedef struct test_queries {
        char *query;
        char *tables[5];
} test_queries_t;

test_queries_t test_queries[] = {
    {.query = "select * from users", .tables = {"users", 0}},
    {.query  = "SELECT \n"
               " c.name AS customer_name,\n"
               " c.email,\n"
               " COUNT(o.id) AS total_orders,\n"
               " SUM(o.total_amount) AS total_spent_in_2024,\n"
               "    (\n"
               "        SELECT\n"
               "            STRING_AGG(p.name, ', ')\n"
               "        FROM\n"
               "            Order_Items oi\n"
               "        INNER JOIN Products p ON oi.product_id = p.id\n"
               "        INNER JOIN Orders o2 ON oi.order_id = o2.id\n"
               "        WHERE\n"
               "            o2.customer_id = c.id\n"
               "            AND p.category = 'Electronics'\n"
               "    ) AS electronics_products\n"
               " FROM\n"
               "    Customers c\n"
               " INNER JOIN Orders o ON c.id = o.customer_id\n"
               " WHERE\n"
               "    o.order_date BETWEEN '2024-01-01' AND '2024-12-31'\n"
               "    AND o.total_amount > 500\n"
               " GROUP BY\n"
               "    c.id, c.name, c.email\n"
               " HAVING\n"
               "    SUM(o.total_amount) > 500\n"
               " ORDER BY\n"
               "    total_spent_in_2024 DESC;",
     .tables = {"order_items", "products", "orders", "customers", 0}},
    {.query  = "insert into users (user_id, username, email) values (45, "
               "'vsanz', 'virgilio.sanz@redis.com')",
     .tables = {"users", 0}},
    {.query =
         "update users set email='virgilio.sanz@gmail.com' where user_id=45",
     .tables = {"users"}},
    {.query = "delete from users where user_id=45", .tables = {"users", 0}},
    {.query  = "CREATE TABLE Companies ( id int, name varchar(50), address "
               "text, email varchar(50), phone varchar(10));",
     .tables = {"companies"}},
    {.query  = "ALTER TABLE Customers ADD phone varchar(10);",
     .tables = {"customers", 0}},
    {.query = "DroP TABLE Companies", .tables = {"companies"}},
    {.query = "DROP TABLE users", .tables = {"users"}},
    {.query = "DROP TABLE likes", .tables = {"likes"}},
    {.query  = "CREATE TABLE users (\n"
               "id SERIAL NOT NULL,\n"
               "name VARCHAR(256) NOT NULL,\n"
               "email VARCHAR(256) NOT NULL,\n"
               "nickname VARCHAR(256) NOT NULL,\n"
               "PRIMARY KEY (id))",
     .tables = {"users"}},
    {.query = "INSERT INTO users (name, email, nickname) VALUES ('Eric Lopez', "
              "'ellismia@example.net', 'user_49') RETURNING users.id",
     .tables = {"users"}},
    {.query = "call proc2()", .tables = {0}},
    {.query = 0, .tables = {0}}};
