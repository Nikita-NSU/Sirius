-- Run in a clean working directory.
CREATE DATABASE university;
USE university;
CREATE TABLE departments (id INT PRIMARY KEY, title STRING UNIQUE NOT NULL);
CREATE TABLE students (
    id INT PRIMARY KEY,
    name STRING NOT NULL,
    department_id INT,
    score DOUBLE,
    FOREIGN KEY (department_id) REFERENCES departments(id)
);
INSERT INTO departments VALUES (1,'Computer Science'), (2,'Mathematics');
INSERT INTO students VALUES (1,'Alice',1,91.0),(2,'Bob',1,75.0),(3,'Carol',2,96.0);
CREATE INDEX ix_score ON students(score);
EXPLAIN SELECT * FROM students WHERE score >= 90.0;
SELECT name, score FROM students WHERE score >= 90.0 ORDER BY score DESC;
SELECT title, COUNT(*) AS n, AVG(score) AS mean_score
FROM students JOIN departments ON students.department_id = departments.id
GROUP BY title HAVING AVG(score) >= 80.0 ORDER BY mean_score DESC;
BEGIN;
UPDATE students SET score = 100.0 WHERE id = 2;
ROLLBACK;
BEGIN;
UPDATE students SET score = 92.0 WHERE id = 1;
COMMIT;
LOAD;
SELECT name, score FROM students WHERE id = 1;
