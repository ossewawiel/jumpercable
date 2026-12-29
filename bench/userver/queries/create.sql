INSERT INTO fruits (id, name, description) VALUES (nextval('fruits_seq'), $1, $2) RETURNING id
