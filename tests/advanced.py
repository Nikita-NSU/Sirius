"""Sirius 1.3: foreign keys, B+ tree, binary format, transactions and grouping."""
from pathlib import Path
import subprocess
import sys
import tempfile

binary = Path(sys.argv[1]).resolve()
count = 0


def run(path, script, success=True, console=False):
    if console:
        result = subprocess.run([str(binary)], input=script, cwd=path, text=True, capture_output=True, timeout=30)
    else:
        file = path / 'test.sql'
        file.write_text(script)
        result = subprocess.run([str(binary), str(file)], cwd=path, text=True, capture_output=True, timeout=30)
    assert (result.returncode == 0) == success and result.returncode >= 0, (script, result.stdout, result.stderr)
    return result


def rows(output):
    return [[x.strip() for x in line.strip().strip('|').split('|')]
            for line in output.splitlines() if line.startswith('|')]


def check(name, base, query, expected=None, success=True):
    global count
    with tempfile.TemporaryDirectory() as tmp:
        result = run(Path(tmp), base + query, success)
        if expected is not None:
            assert rows(result.stdout) == expected, (name, rows(result.stdout), expected)
    count += 1
    print('PASS', name)


base = 'CREATE DATABASE d; USE d; CREATE TABLE p (id INT PRIMARY KEY); INSERT INTO p VALUES (1),(2); CREATE TABLE c (id INT PRIMARY KEY, ref INT REFERENCES p(id)); INSERT INTO c VALUES (1,1),(2,NULL); '
check('FK valid inline', base, 'SELECT * FROM c;', [['ID','REF'],['1','1'],['2','NULL']])
check('FK valid table-level', base, 'CREATE TABLE c2 (ref INT, FOREIGN KEY (ref) REFERENCES p(id)); INSERT INTO c2 VALUES (2); SELECT * FROM c2;', [['REF'],['2']])
for query in ['INSERT INTO c VALUES (3,99);','UPDATE c SET ref = 99 WHERE id = 1;', 'DELETE FROM p WHERE id = 1;', 'UPDATE p SET id = 3 WHERE id = 1;', 'TRUNCATE TABLE p;', 'DROP TABLE p;', 'RENAME TABLE p TO q;', 'RENAME COLUMN id TO q FROM p;', 'CREATE TABLE z (ref STRING REFERENCES p(id));', 'CREATE TABLE z (ref INT REFERENCES nonexistent(id));','CREATE TABLE z (ref INT REFERENCES c(ref));']:
    check('reject '+query, base, query, success=False)
check('drop child allowed', base, 'DROP TABLE c; DROP TABLE p; SHOW TABLES;', [])
check('nullable FK', base, 'UPDATE c SET ref = NULL WHERE id = 1; DELETE FROM p WHERE id = 1; SELECT id FROM p;', [['ID'],['2']])
check('self-reference', 'CREATE DATABASE d; USE d; ', 'CREATE TABLE node (id INT PRIMARY KEY, parent INT REFERENCES node(id)); INSERT INTO node VALUES (1,NULL),(2,1); SELECT id FROM node;', [['ID'],['1'],['2']])
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    result = run(path, base + '\nDELETE FROM p;\nINSERT INTO c VALUES (3,2),(4,9);\nRENAME COLUMN id TO other FROM p;\nSELECT * FROM p; SELECT * FROM c; SAVE;\n.exit\n', console=True)
    assert result.stderr.count('FOREIGN KEY') == 3, result.stderr
    assert rows(result.stdout) == [['ID'],['1'],['2'],['ID','REF'],['1','1'],['2','NULL']]
    run(path, 'USE d; DELETE FROM p WHERE id = 1;', False)
    count += 1
    print('PASS FK rollback and CSV metadata persistence')

base = 'CREATE DATABASE d; USE d; CREATE TABLE t (id INT PRIMARY KEY, g STRING, score INT); INSERT INTO t VALUES (1,\'a\',10),(2,\'a\',20),(3,\'b\',NULL),(4,NULL,5); '
check('group multiple aggregates', base, 'SELECT g, COUNT(*), SUM(score), AVG(score) FROM t GROUP BY g ORDER BY g;', [['G','COUNT(*)','SUM(SCORE)','AVG(SCORE)'],['NULL','1','5','5'],['a','2','30','15'],['b','1','NULL','NULL']])
check('having hidden aggregate', base, 'SELECT g, COUNT(*) AS n FROM t GROUP BY g HAVING SUM(score) > 10 ORDER BY n DESC;', [['G','N'],['a','2']])
check('empty grouped', base, 'SELECT g, COUNT(*) FROM t WHERE id = 99 GROUP BY g;', [['G','COUNT(*)']])
check('global multi aggregate', base, 'SELECT COUNT(*), COUNT(score), MIN(score), MAX(score) FROM t;', [['COUNT(*)','COUNT(SCORE)','MIN(SCORE)','MAX(SCORE)'],['4','3','5','20']])
check('invalid ungrouped projection', base, 'SELECT id, COUNT(*) FROM t;', success=False)
check('AST parentheses', base, 'SELECT id FROM t WHERE (id = 1 OR id = 2) AND (score > 10 OR g IS NULL);', [['ID'],['2']])
check('AST nested precedence', base, 'SELECT id FROM t WHERE id = 1 OR (id = 2 AND (score = 20 OR id = 9));', [['ID'],['1'],['2']])
check('grouped join', base, 'CREATE TABLE u (ref INT, label STRING); INSERT INTO u VALUES (1,\'x\'),(2,\'x\'),(3,\'y\'); SELECT label, COUNT(*) AS n FROM t JOIN u ON t.id = u.ref GROUP BY label ORDER BY n DESC;', [['LABEL','N'],['x','2'],['y','1']])
check('order by alias', base, 'SELECT id AS ident FROM t ORDER BY ident DESC LIMIT 1;', [['IDENT'],['4']])
check('invalid having type with empty result', base, 'SELECT g, COUNT(*) FROM t WHERE id = 99 GROUP BY g HAVING COUNT(*) > \'a\';', success=False)
check('AST invalid parentheses', base, 'SELECT id FROM t WHERE (id = 1;', success=False)

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    # More than 32*32 keys forces a third tree level. Duplicate 7 spans many leaves.
    values = ','.join(f'({i},{i%11})' for i in range(1200))
    base = 'CREATE DATABASE d; USE d; CREATE TABLE t (id INT PRIMARY KEY, k INT); INSERT INTO t VALUES '+values+'; INSERT INTO t VALUES (1200,NULL); '
    query = 'SELECT id FROM t WHERE k = 7; SELECT COUNT(*) FROM t WHERE k >= 8; SELECT COUNT(*) FROM t WHERE k < 2; SELECT COUNT(*) FROM t WHERE k <= 3; SELECT COUNT(*) FROM t WHERE k > 9; '
    scan = rows(run(path, base + 'SAVE;' + query).stdout)
    indexed = run(path, 'USE d; CREATE INDEX ix ON t(k); EXPLAIN SELECT * FROM t WHERE k = 7; EXPLAIN SELECT id FROM t WHERE id = 2; ' + query + 'SAVE;')
    assert scan == rows(indexed.stdout)
    assert 'B+ Tree Index Scan: IX' in indexed.stdout and 'Hash Index Scan: ID' in indexed.stdout
    result = run(path, 'USE d; UPDATE t SET k = 99 WHERE id = 0; DELETE FROM t WHERE id = 1; INSERT INTO t VALUES (2000,99); SELECT id FROM t WHERE k = 99; DROP INDEX ix; EXPLAIN SELECT * FROM t WHERE k = 99;')
    assert rows(result.stdout) == [['ID'],['0'],['2000']] and 'Full Scan' in result.stdout
    count += 1
    print('PASS multilevel B+ tree, duplicate boundaries, all range operators, lazy rebuild and drop')

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    base = 'CREATE DATABASE d; USE d; CREATE TABLE p (id INT PRIMARY KEY, x DOUBLE, s STRING, b BOOL); INSERT INTO p VALUES (-1,0.123456789,\'a,b;\',TRUE),(2,NULL,NULL,FALSE); CREATE TABLE c (ref INT REFERENCES p(id)); INSERT INTO c VALUES (-1); CREATE INDEX ix ON p(x); SAVE BINARY;'
    run(path, base)
    data = path/'databases/D/database.sdb'
    assert data.read_bytes().startswith(b'SIRIUS13')
    result = run(path, 'USE d; SELECT * FROM p ORDER BY id; EXPLAIN SELECT * FROM p WHERE x > 0.0;')
    assert rows(result.stdout) == [['ID','X','S','B'],['-1','0.123456789','a,b;','true'],['2','NULL','NULL','false']]
    assert 'B+ Tree Index Scan: IX' in result.stdout
    run(path, 'USE d; DELETE FROM p WHERE id = -1;', False)
    run(path, 'USE d; BEGIN; UPDATE p SET x = 1.0 WHERE id = -1; ROLLBACK; SAVE;')
    assert rows(run(path, 'USE d; SELECT x FROM p WHERE id = -1;').stdout) == [['X'],['0.123456789']]
    run(path, 'USE d; BEGIN; UPDATE p SET x = 2.0 WHERE id = -1; COMMIT;')
    assert rows(run(path, 'USE d; SELECT x FROM p WHERE id = -1;').stdout) == [['X'],['2']]
    run(path, 'USE d; BEGIN; UPDATE p SET x = 3.0 WHERE id = -1;', False)
    assert rows(run(path, 'USE d; SELECT x FROM p WHERE id = -1;').stdout) == [['X'],['2']]
    run(path, 'USE d; BEGIN; SAVE;', False)
    run(path, 'USE d; COMMIT;', False)
    run(path, 'USE d; BEGIN; BEGIN;', False)
    run(path, 'USE d; BEGIN; CREATE TABLE z (a INT);', False)
    run(path, 'USE d; BEGIN; UPDATE p SET x = 9.0 WHERE id = -1; DELETE FROM p WHERE id = -1;', False)
    assert rows(run(path, 'USE d; SELECT x FROM p WHERE id = -1;').stdout) == [['X'],['2']]
    data.write_bytes(data.read_bytes()[:-2])
    run(path, 'USE d;', False)
    count += 1
    print('PASS binary roundtrip, metadata, transactions and truncated file rejection')

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    run(path, 'CREATE DATABASE d; USE d; CREATE TABLE t (id INT); INSERT INTO t VALUES (1); SAVE;')
    run(path, 'USE d; SAVE BINARY; RENAME TABLE t TO t2; DROP TABLE t2; CREATE TABLE t (id INT); INSERT INTO t VALUES (9); SAVE;')
    assert rows(run(path, 'USE d; SELECT id FROM t;').stdout) == [['ID'],['9']]
    count += 1
    print('PASS CSV migration, binary rename/drop/recreate')

print(f'Passed {count} advanced scenarios')
