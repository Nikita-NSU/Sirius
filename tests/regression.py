"""Black-box regression tests. Every test starts with an empty database directory."""
from pathlib import Path
import subprocess
import sys
import tempfile

binary = Path(sys.argv[1]).resolve()

def run(path, script, success=True):
    file = path / 'test.sirius'
    file.write_text(script, encoding='utf-8')
    result = subprocess.run([str(binary), str(file)], cwd=path, text=True, capture_output=True, timeout=30)
    assert (result.returncode == 0) == success, (script, result.stdout, result.stderr, result.returncode)
    assert result.returncode >= 0, (script, result.stderr)
    return result.stdout

def rows(output):
    return [[x.strip() for x in line.strip().strip('|').split('|')] for line in output.splitlines() if line.startswith('|')]

if len(sys.argv) > 2:
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp), Path(sys.argv[2]).read_text())
    print('Demo passed')
    sys.exit(0)

base = 'CREATE DATABASE d; USE d; CREATE TABLE t (id INT, name STRING, num DOUBLE); INSERT INTO t VALUES (1,"a",0.123456789), (2,NULL,2.0), (3,"b",3.0), (4,NULL,4.0); '
cases = [
    ('empty select', 'SELECT id FROM t WHERE id == 99;', [['ID']]),
    ('empty ordered select', 'SELECT id FROM t WHERE id == 99 ORDER BY id;', [['ID']]),
    ('empty count', 'SELECT COUNT(*) FROM t WHERE id == 99;', [['COUNT(*)'],['0']]),
    ('count column', 'SELECT COUNT(name) FROM t WHERE id == 1;', [['COUNT(NAME)'],['1']]),
    ('empty sum', 'SELECT SUM(num) FROM t WHERE id == 99;', [['SUM(NUM)'],['NULL']]),
    ('empty avg', 'SELECT AVG(num) FROM t WHERE id == 99;', [['AVG(NUM)'],['NULL']]),
    ('empty min', 'SELECT MIN(num) FROM t WHERE id == 99;', [['MIN(NUM)'],['NULL']]),
    ('empty max', 'SELECT MAX(num) FROM t WHERE id == 99;', [['MAX(NUM)'],['NULL']]),
    ('AND precedence', 'SELECT id FROM t WHERE id = 1 OR id = 2 AND id = 3;', [['ID'],['1']]),
    ('null comparison', 'SELECT id FROM t WHERE name != "a";', [['ID'],['3']]),
    ('is null', 'SELECT id FROM t WHERE name IS NULL;', [['ID'],['2'],['4']]),
    ('is not null', 'SELECT id FROM t WHERE name IS NOT NULL;', [['ID'],['1'],['3']]),
    ('distinct null', 'SELECT DISTINCT name FROM t ORDER BY name;', [['NAME'],['NULL'],['a'],['b']]),
    ('distinct limit', 'SELECT DISTINCT name FROM t ORDER BY name LIMIT 2;', [['NAME'],['NULL'],['a']]),
    ('delete zero', 'DELETE FROM t WHERE id > 0 LIMIT 0; SELECT COUNT(*) FROM t;', [['COUNT(*)'],['4']]),
    ('delete limit', 'DELETE FROM t WHERE id > 0 LIMIT 2; SELECT id FROM t;', [['ID'],['3'],['4']]),
    ('update zero', 'UPDATE t SET id = 99 WHERE id > 0 LIMIT 0; SELECT id FROM t;', [['ID'],['1'],['2'],['3'],['4']]),
    ('update null', 'UPDATE t SET name = NULL WHERE id = 1; SELECT COUNT(name) FROM t;', [['COUNT(NAME)'],['1']]),
    ('select limit', 'SELECT id FROM t ORDER BY id DESC LIMIT 2;', [['ID'],['4'],['3']]),
    ('alias alignment', 'SELECT id, name AS label FROM t LIMIT 1;', [['ID','LABEL'],['1','a']]),
    ('LIKE wildcard', 'SELECT id FROM t WHERE name LIKE "%" AND id > 1;', [['ID'],['3']]),
    ('LIKE underscore', 'SELECT id FROM t WHERE name LIKE "_";', [['ID'],['1'],['3']]),
    ('numeric comparison', 'SELECT id FROM t WHERE num >= 3;', [['ID'],['3'],['4']]),
    ('join filtered', 'CREATE TABLE u (ref INT, title STRING); INSERT INTO u VALUES (1,"x"),(1,"y"),(7,"z"),(NULL,"n"); SELECT id,title FROM t INNER JOIN u ON t.id = u.ref WHERE title = "y";', [['ID','TITLE'],['1','y']]),
    ('left join', 'CREATE TABLE u (ref INT); INSERT INTO u VALUES (1),(7); SELECT id,ref FROM t LEFT JOIN u ON t.id = u.ref ORDER BY id;', [['ID','REF'],['1','1'],['2','NULL'],['3','NULL'],['4','NULL']]),
    ('right join', 'CREATE TABLE u (ref INT); INSERT INTO u VALUES (1),(7); SELECT id,ref FROM t RIGHT JOIN u ON t.id = u.ref ORDER BY ref;', [['ID','REF'],['1','1'],['NULL','7']]),
    ('full join', 'CREATE TABLE u (ref INT); INSERT INTO u VALUES (1),(7); SELECT id,ref FROM t FULL JOIN u ON t.id = u.ref ORDER BY id;', [['ID','REF'],['NULL','7'],['1','1'],['2','NULL'],['3','NULL'],['4','NULL']]),
    ('save/load text', 'INSERT INTO t VALUES (5,"A,B;--C""D",5.0); SAVE; LOAD; SELECT name FROM t WHERE id = 5;', [['NAME'],['A,B;--C"D']]),
    ('precision', 'SAVE; LOAD; SELECT num FROM t WHERE id = 1;', [['NUM'],['0.123456789']]),
    ('use switch', 'CREATE DATABASE other; USE other; USE d; SELECT COUNT(*) FROM t;', [['COUNT(*)'],['4']]),
    ('rename persistence', 'RENAME TABLE t TO newtable; LOAD; SELECT COUNT(*) FROM newtable;', [['COUNT(*)'],['4']]),
    ('drop persistence', 'SAVE; DROP TABLE t; LOAD; SHOW TABLES;', []),
]
for name, query, expected in cases:
    with tempfile.TemporaryDirectory() as tmp:
        actual = rows(run(Path(tmp), base + query))
        assert actual == expected, (name, actual, expected)
        print('PASS', name)

errors = [
    'INSERT INTO t VALUES (999999999999999999999,"x",1.0);',
    'INSERT INTO t VALUES (8 "x",1.0);',
    'SELECT * FROM t ORDER id;',
    'SELECT * FROM t WHERE id = "x";',
    'UPDATE t SET id = "x";',
    'DELETE FROM t BAD;',
    'ALTER TABLE t ADD COLUMN id INT;',
    'CREATE TABLE broken (id INT name STRING);',
    'SELECT id FROM t',
    'INSERT INTO t VALUES (8,"unclosed,1.0);',
    'CREATE TABLE u (id INT); RENAME TABLE t TO u;',
    'SELECT SUM(name) FROM t;',
    'CREATE TABLE u (id INT); SELECT * FROM t JOIN u ON t.id = u.id WHERE id = 1;',
]
for query in errors:
    with tempfile.TemporaryDirectory() as tmp:
        run(Path(tmp), base + query, False)
        print('PASS rejected', query)
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    run(path, base + 'SAVE;')
    assert rows(run(path, 'USE d; SELECT COUNT(*) FROM t;')) == [['COUNT(*)'], ['4']]
    data = path / 'databases/D/data/T.dat'
    data.write_text('broken,row\n')
    run(path, 'USE d;', False)
    print('PASS cross-process persistence and corrupted data rejection')
print(f'Passed {len(cases) + len(errors) + 1} scenarios')
