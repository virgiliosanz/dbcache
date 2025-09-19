#pragma once

typedef struct test_queries {
        char *query;
        char *tables[5];
} test_queries_s;

test_queries_s test_queries[] = {
        { "SELECT * FROM employees;", { "employees", 0, 0, 0, 0 } },
        { "SELECT id, name, salary FROM employees WHERE salary > 50000;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT name, department FROM employees WHERE department = 'HR' ORDER BY "
          "name;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT COUNT(*) FROM employees;", { "employees", 0, 0, 0, 0 } },
        { "SELECT AVG(salary) FROM employees;", { "employees", 0, 0, 0, 0 } },
        { "SELECT department, AVG(salary) FROM employees GROUP BY department;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT department, COUNT(*) FROM employees GROUP BY department HAVING "
          "COUNT(*) > 10;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, d.name FROM employees e JOIN departments d ON "
          "e.department_id = d.id;",
          { "employees", "departments", 0, 0, 0 } },
        { "SELECT e.name, d.name FROM employees e LEFT JOIN departments d ON "
          "e.department_id = d.id;",
          { "employees", "departments", 0, 0, 0 } },
        { "SELECT e.name, d.name FROM employees e RIGHT JOIN departments d ON "
          "e.department_id = d.id;",
          { "employees", "departments", 0, 0, 0 } },
        { "SELECT e.name, d.name FROM employees e FULL OUTER JOIN departments d ON "
          "e.department_id = d.id;",
          { "employees", "departments", 0, 0, 0 } },
        { "SELECT name FROM employees WHERE id IN (SELECT employee_id FROM projects "
          "WHERE project_name = 'Project A');",
          { "employees", "projects", 0, 0, 0 } },
        { "SELECT name FROM employees WHERE EXISTS (SELECT 1 FROM projects WHERE "
          "project_name = 'Project A' AND employee_id = employees.id);",
          { "employees", "projects", 0, 0, 0 } },
        { "INSERT INTO employees (name, department, salary) VALUES ('John Doe', "
          "'IT', 60000);",
          { "employees", 0, 0, 0, 0 } },
        { "INSERT INTO employees (name, department, salary) SELECT name, 'IT', "
          "salary FROM employees WHERE department = 'HR';",
          { "employees", 0, 0, 0, 0 } },
        { "UPDATE employees SET salary = salary * 1.1 WHERE department = 'IT';",
          { "employees", 0, 0, 0, 0 } },
        { "UPDATE employees SET department = 'HR' WHERE name = 'Jane Doe';",
          { "employees", 0, 0, 0, 0 } },
        { "DELETE FROM employees WHERE id = 10;", { "employees", 0, 0, 0, 0 } },
        { "DELETE FROM employees WHERE department = 'IT' AND salary < 50000;",
          { "employees", 0, 0, 0, 0 } },
        { "CREATE TABLE employees (id INT PRIMARY KEY, name VARCHAR(100), "
          "department VARCHAR(50), salary DECIMAL(10, 2));",
          { "employees", 0, 0, 0, 0 } },
        { "CREATE TABLE departments (id INT PRIMARY KEY, name VARCHAR(100));",
          { "departments", 0, 0, 0, 0 } },
        { "CREATE INDEX idx_department ON employees(department);",
          { "employees", 0, 0, 0, 0 } },
        { "CREATE UNIQUE INDEX idx_unique_name ON employees(name);",
          { "employees", 0, 0, 0, 0 } },
        { "CREATE VIEW high_earners AS SELECT name, salary FROM employees WHERE "
          "salary > 80000;",
          { "employees", 0, 0, 0, 0 } },
        { "ALTER TABLE employees ADD COLUMN hire_date DATE;",
          { "employees", 0, 0, 0, 0 } },
        { "ALTER TABLE employees DROP COLUMN hire_date;",
          { "employees", 0, 0, 0, 0 } },
        { "ALTER TABLE employees MODIFY COLUMN salary DECIMAL(12, 2);",
          { "employees", 0, 0, 0, 0 } },
        { "ALTER TABLE employees RENAME COLUMN name TO full_name;",
          { "employees", 0, 0, 0, 0 } },
        { "DROP TABLE employees;", { "employees", 0, 0, 0, 0 } },
        { "DROP INDEX idx_department ON employees;",
          { "employees", 0, 0, 0, 0 } },
        { "DROP VIEW high_earners;", { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, p.project_name FROM employees e INNER JOIN projects p ON "
          "e.id = p.employee_id WHERE e.salary > 50000;",
          { "employees", "projects", 0, 0, 0 } },
        { "SELECT e.name, e.salary, d.name AS department_name FROM employees e "
          "INNER JOIN departments d ON e.department_id = d.id WHERE e.salary > "
          "(SELECT AVG(salary) FROM employees);",
          { "employees", "departments", 0, 0, 0 } },
        { "INSERT INTO employees (id, name, department, salary) VALUES (1, 'Alice', "
          "'HR', 70000), (2, 'Bob', 'IT', 60000), (3, 'Charlie', 'Finance', 80000);",
          { "employees", 0, 0, 0, 0 } },
        { "UPDATE employees SET salary = salary + 5000 WHERE id IN (SELECT id FROM "
          "employees WHERE department = 'IT');",
          { "employees", 0, 0, 0, 0 } },
        { "DELETE FROM employees WHERE id = (SELECT id FROM employees WHERE name = "
          "'Alice');",
          { "employees", 0, 0, 0, 0 } },
        { "CREATE TABLE projects (id INT PRIMARY KEY, project_name VARCHAR(100), "
          "employee_id INT, FOREIGN KEY (employee_id) REFERENCES employees(id));",
          { "projects", 0, 0, 0, 0 } },
        { "ALTER TABLE projects ADD CONSTRAINT fk_employee FOREIGN KEY "
          "(employee_id) REFERENCES employees(id);",
          { "projects", 0, 0, 0, 0 } },
        { "DROP TABLE projects;", { "projects", 0, 0, 0, 0 } },
        { "SELECT * FROM employees, departments WHERE employees.department_id = "
          "departments.id;",
          { "employees", "departments", 0, 0, 0 } },
        { "SELECT e.name, d.name, p.project_name FROM employees e, departments d, "
          "projects p WHERE e.department_id = d.id AND e.id = p.employee_id;",
          { "employees", "departments", "projects", 0, 0 } },
        { "SELECT e.name, d.name, p.project_name FROM employees e, departments d, "
          "projects p WHERE e.department_id = d.id AND e.id = p.employee_id AND "
          "d.name = 'IT';",
          { "employees", "departments", "projects", 0, 0 } },
        { "SELECT e.name, d.name, p.project_name FROM employees e, departments d, "
          "projects p WHERE e.department_id = d.id AND e.id = p.employee_id AND "
          "e.salary > 50000;",
          { "employees", "departments", "projects", 0, 0 } },
        { "SELECT department, MAX(salary) FROM employees GROUP BY department;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT department, MIN(salary) FROM employees GROUP BY department;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, (SELECT COUNT(*) FROM projects p WHERE p.employee_id = "
          "e.id) AS project_count FROM employees e;",
          { "employees", "projects", 0, 0, 0 } },
        { "SELECT e.name, p.project_name FROM employees e CROSS JOIN projects p;",
          { "employees", "projects", 0, 0, 0 } },
        { "SELECT e.name, COUNT(p.id) AS project_count FROM employees e LEFT JOIN "
          "projects p ON e.id = p.employee_id GROUP BY e.name;",
          { "employees", "projects", 0, 0, 0 } },
        { "SELECT e.name, d.name AS department_name, COUNT(p.id) AS project_count "
          "FROM employees e INNER JOIN departments d ON e.department_id = d.id LEFT "
          "JOIN projects p ON e.id = p.employee_id GROUP BY e.name, d.name;",
          { "employees", "departments", "projects", 0, 0 } },
        { "SELECT e.name, e.salary FROM employees e WHERE e.salary BETWEEN 50000 "
          "AND 100000;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary FROM employees e WHERE e.name LIKE 'A%';",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary FROM employees e WHERE e.name LIKE '%son';",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary FROM employees e WHERE e.name LIKE '_a%';",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary FROM employees e WHERE e.salary IN (50000, "
          "60000, 70000);",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary FROM employees e WHERE e.salary NOT IN (50000, "
          "60000, 70000);",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary FROM employees e WHERE e.salary IS 0;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary FROM employees e WHERE e.salary IS NOT 0;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.department FROM employees e UNION SELECT name, "
          "department FROM former_employees;",
          { "employees", "former_employees", 0, 0, 0 } },
        { "SELECT e.name, e.department FROM employees e UNION ALL SELECT name, "
          "department FROM former_employees;",
          { "employees", "former_employees", 0, 0, 0 } },
        { "SELECT e.name, e.department FROM employees e INTERSECT SELECT name, "
          "department FROM former_employees;",
          { "employees", "former_employees", 0, 0, 0 } },
        { "SELECT e.name, e.department FROM employees e EXCEPT SELECT name, "
          "department FROM former_employees;",
          { "employees", "former_employees", 0, 0, 0 } },
        { "SELECT e.name, e.salary FROM employees e ORDER BY e.salary DESC;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary FROM employees e ORDER BY e.department, e.salary "
          "DESC;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary FROM employees e LIMIT 10;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary FROM employees e OFFSET 5 LIMIT 10;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary, RANK() OVER (PARTITION BY e.department ORDER BY "
          "e.salary DESC) as salary_rank FROM employees e;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary, DENSE_RANK() OVER (PARTITION BY e.department "
          "ORDER BY e.salary DESC) as salary_rank FROM employees e;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary, ROW_NUMBER() OVER (PARTITION BY e.department "
          "ORDER BY e.salary DESC) as salary_row FROM employees e;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary, NTILE(4) OVER (ORDER BY e.salary DESC) as "
          "salary_quartile FROM employees e;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary, LEAD(e.salary, 1) OVER (ORDER BY e.salary) as "
          "next_salary FROM employees e;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary, LAG(e.salary, 1) OVER (ORDER BY e.salary) as "
          "previous_salary FROM employees e;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary, FIRST_VALUE(e.salary) OVER (ORDER BY e.salary) "
          "as min_salary FROM employees e;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, e.salary, LAST_VALUE(e.salary) OVER (ORDER BY e.salary) "
          "as max_salary FROM employees e;",
          { "employees", 0, 0, 0, 0 } },
        { "CREATE PROCEDURE raise_salary (IN employee_id INT, IN increase "
          "DECIMAL(10, 2)) BEGIN UPDATE employees SET salary = salary + increase "
          "WHERE id = employee_id; END;",
          { "employees", 0, 0, 0, 0 } },
        { "CALL raise_salary(1, 5000);", { "employees", 0, 0, 0, 0 } },
        { "CREATE FUNCTION get_department_salary (dept VARCHAR(50)) RETURNS "
          "DECIMAL(10, 2) BEGIN RETURN (SELECT AVG(salary) FROM employees WHERE "
          "department = dept); END;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT get_department_salary('IT');", { "employees", 0, 0, 0, 0 } },
        { "CREATE TRIGGER before_employee_insert BEFORE INSERT ON employees FOR "
          "EACH ROW SET NEW.hire_date = CURDATE();",
          { "employees", 0, 0, 0, 0 } },
        { "CREATE TRIGGER after_employee_update AFTER UPDATE ON employees FOR EACH "
          "ROW BEGIN IF OLD.salary <> NEW.salary THEN INSERT INTO salary_changes "
          "(employee_id, old_salary, new_salary, change_date) VALUES (OLD.id, "
          "OLD.salary, NEW.salary, NOW()); END IF; END;",
          { "employees", "salary_changes", 0, 0, 0 } },
        { "CREATE TRIGGER before_employee_delete BEFORE DELETE ON employees FOR "
          "EACH ROW BEGIN INSERT INTO deleted_employees (id, name, department, "
          "salary, delete_date) VALUES (OLD.id, OLD.name, OLD.department, "
          "OLD.salary, NOW()); END;",
          { "employees", "deleted_employees", 0, 0, 0 } },
        { "SAVEPOINT sp1;", { 0, 0, 0, 0, 0 } },
        { "INSERT INTO employees (id, name, department, salary) VALUES (4, 'David', "
          "'Marketing', 65000);",
          { "employees", 0, 0, 0, 0 } },
        { "SAVEPOINT sp2;", { 0, 0, 0, 0, 0 } },
        { "UPDATE employees SET salary = 70000 WHERE id = 4;",
          { "employees", 0, 0, 0, 0 } },
        { "ROLLBACK TO sp2;", { 0, 0, 0, 0, 0 } },
        { "SELECT * FROM employees WHERE id = 4;",
          { "employees", 0, 0, 0, 0 } },
        { "COMMIT;", { 0, 0, 0, 0, 0 } },
        { "SELECT * FROM employees;", { "employees", 0, 0, 0, 0 } },
        { "SET TRANSACTION ISOLATION LEVEL READ COMMITTED;",
          { 0, 0, 0, 0, 0 } },
        { "START TRANSACTION;", { 0, 0, 0, 0, 0 } },
        { "INSERT INTO employees (id, name, department, salary) VALUES (5, 'Eve', "
          "'Sales', 72000);",
          { "employees", 0, 0, 0, 0 } },
        { "COMMIT;", { 0, 0, 0, 0, 0 } },
        { "ROLLBACK;", { 0, 0, 0, 0, 0 } },
        { "LOCK TABLES employees READ;", { "employees", 0, 0, 0, 0 } },
        { "UNLOCK TABLES;", { 0, 0, 0, 0, 0 } },
        { "GRANT SELECT, INSERT, UPDATE ON employees TO 'user'@'localhost';",
          { "employees", 0, 0, 0, 0 } },
        { "REVOKE INSERT ON employees FROM 'user'@'localhost';",
          { "employees", 0, 0, 0, 0 } },
        { "CREATE USER 'new_user'@'localhost' IDENTIFIED BY 'password';",
          { 0, 0, 0, 0, 0 } },
        { "DROP USER 'new_user'@'localhost';", { 0, 0, 0, 0, 0 } },
        { "ALTER USER 'user'@'localhost' IDENTIFIED BY 'new_password';",
          { 0, 0, 0, 0, 0 } },
        { "SHOW TABLES;", { 0, 0, 0, 0, 0 } },
        { "SHOW COLUMNS FROM employees;", { "employees", 0, 0, 0, 0 } },
        { "SHOW INDEXES FROM employees;", { "employees", 0, 0, 0, 0 } },
        { "SHOW CREATE TABLE employees;", { "employees", 0, 0, 0, 0 } },
        { "DESCRIBE employees;", { "employees", 0, 0, 0, 0 } },
        { "EXPLAIN SELECT * FROM employees;", { "employees", 0, 0, 0, 0 } },
        { "OPTIMIZE TABLE employees;", { "employees", 0, 0, 0, 0 } },
        { "ANALYZE TABLE employees;", { "employees", 0, 0, 0, 0 } },
        { "CHECK TABLE employees;", { "employees", 0, 0, 0, 0 } },
        // Additional less common SELECT queries
        { "SELECT DISTINCT department FROM employees;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, COUNT(p.id) FROM employees e LEFT JOIN projects p ON e.id "
          "= p.employee_id GROUP BY e.name HAVING COUNT(p.id) > 1;",
          { "employees", "projects", 0, 0, 0 } },
        { "SELECT department, COUNT(*) OVER (PARTITION BY department) as "
          "department_count FROM employees;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT *, (salary / (SELECT MAX(salary) FROM employees)) * 100 AS "
          "salary_percent FROM employees;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT department, RANK() OVER (ORDER BY AVG(salary) DESC) AS "
          "department_rank FROM employees GROUP BY department;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e1.name, e2.name AS colleague FROM employees e1, employees e2 "
          "WHERE e1.department = e2.department AND e1.id <> e2.id;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT department, PERCENT_RANK() OVER (ORDER BY AVG(salary)) AS "
          "salary_percent_rank FROM employees GROUP BY department;",
          { "employees", 0, 0, 0, 0 } },
        { "SELECT e.name, COUNT(p.id) FILTER (WHERE p.project_name = 'Project A') "
          "AS project_a_count FROM employees e LEFT JOIN projects p ON e.id = "
          "p.employee_id GROUP BY e.name;",
          { "employees", "projects", 0, 0, 0 } },
        { "SELECT e.name, STRING_AGG(p.project_name, ', ') AS projects FROM "
          "employees e LEFT JOIN projects p ON e.id = p.employee_id GROUP BY "
          "e.name;",
          { "employees", "projects", 0, 0, 0 } },
        { "SELECT e.name, JSON_AGG(p.project_name) AS projects FROM employees e "
          "LEFT JOIN projects p ON e.id = p.employee_id GROUP BY e.name;",
          { "employees", "projects", 0, 0, 0 } },
        { "SELECT e.name, d.name AS department_name FROM employees e JOIN "
          "departments d ON e.department_id = d.id WHERE d.name IN ('IT', 'HR');",
          { "employees", "departments", 0, 0, 0 } },
        { "SELECT e.name, e.start_date, LEAD(e.start_date) OVER (PARTITION BY "
          "e.department ORDER BY e.start_date) AS next_start_date FROM employees e;",
          { "employees", 0, 0, 0, 0 } },
        { .query = "select * from users", .tables = { "users", 0 } },
        { .query  = "SELECT \n"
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
          .tables = { "order_items", "products", "orders", "customers", 0 } },
        { .query  = "insert into users (user_id, username, email) values (45, "
                    "'vsanz', 'virgilio.sanz@redis.com')",
          .tables = { "users", 0 } },
        { .query =
                  "update users set email='virgilio.sanz@gmail.com' where user_id=45",
          .tables = { "users" } },
        { .query  = "delete from users where user_id=45",
          .tables = { "users", 0 } },
        { .query = "CREATE TABLE Companies ( id int, name varchar(50), address "
                   "text, email varchar(50), phone varchar(10));",
          .tables = { "companies" } },
        { .query  = "ALTER TABLE Customers ADD phone varchar(10);",
          .tables = { "customers", 0 } },
        { .query = "DroP TABLE Companies", .tables = { "companies" } },
        { .query = "DROP TABLE users", .tables = { "users" } },
        { .query = "DROP TABLE likes", .tables = { "likes" } },
        { .query  = "CREATE TABLE users (\n"
                    "id SERIAL NOT NULL,\n"
                    "name VARCHAR(256) NOT NULL,\n"
                    "email VARCHAR(256) NOT NULL,\n"
                    "nickname VARCHAR(256) NOT NULL,\n"
                    "PRIMARY KEY (id))",
          .tables = { "users" } },
        { .query =
                  "INSERT INTO users (name, email, nickname) VALUES ('Eric Lopez', "
                  "'ellismia@example.net', 'user_49') RETURNING users.id",
          .tables = { "users" } },
        // { .query = "call store_procedure_2();", .tables = { 0 } },
        { .query = "select pg_catalog.version()", .tables = { 0 } },
        { .query =
                  "SELECT t.oid, typarray FROM pg_type t JOIN pg_namespace ns ON "
                  "typnamespace = ns.oid WHERE typname = 'hstore';",
          .tables = { "pg_type", "pg_namespace" } },
        { .query = "select current_schema()", .tables = { 0 } },
        { .query =
                  "SELECT pg_catalog.pg_class.relname FROM pg_catalog.pg_class JOIN "
                  "pg_catalog.pg_namespace ON pg_catalog.pg_namespace.oid = "
                  "pg_catalog.pg_class.relnamespace WHERE pg_catalog.pg_class.relname = "
                  "'Stores' AND pg_catalog.pg_class.relkind = ANY (ARRAY['r', 'p', 'f', "
                  "'v', 'm']) AND "
                  "pg_catalog.pg_table_is_visible(pg_catalog.pg_class.oid) AND "
                  "pg_catalog.pg_namespace.nspname != 'pg_catalog'",
          .tables = { "pg_catalog", "pg_namespace" } },
        { .query =
                  "UPDATE \"ProductsStore\" SET \"Stock\"=(\"ProductsStore\".\"Stock\" "
                  "- 4) WHERE \"ProductsStore\".\"StoreID\" = "
                  "'01JQYM8YVCZXS845NR265BNJHC' AND \"ProductsStore\".\"ProductID\" = "
                  "'01JQYM9RWM46YW7K672D79D00M'",
          .tables = { "\"productsstore\"" } },
        { .query = 0, .tables = { 0 } }
};
