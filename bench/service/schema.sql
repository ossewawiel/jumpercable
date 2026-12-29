-- The tables and the data of the public comparison application, written down here in our own form.
-- `bench/README.md` says how the two were compared.
CREATE TABLE fruits (
    id bigint PRIMARY KEY,
    name varchar(255) NOT NULL UNIQUE,
    description varchar(255)
);
CREATE TABLE stores (
    id bigint PRIMARY KEY,
    name varchar(255) NOT NULL UNIQUE,
    currency varchar(255) NOT NULL,
    address varchar(255) NOT NULL,
    city varchar(255) NOT NULL,
    country varchar(255) NOT NULL
);
CREATE TABLE store_fruit_prices (
    store_id bigint NOT NULL REFERENCES stores,
    fruit_id bigint NOT NULL REFERENCES fruits,
    price numeric(12, 2) NOT NULL,
    PRIMARY KEY (fruit_id, store_id)
);
CREATE SEQUENCE fruits_seq START WITH 11;
CREATE SEQUENCE stores_seq START WITH 9;

INSERT INTO fruits (id, name, description) VALUES
    (1, 'Apple', 'Hearty fruit'),
    (2, 'Pear', 'Juicy fruit'),
    (3, 'Banana', 'Tropical yellow fruit'),
    (4, 'Orange', 'Citrus fruit rich in vitamin C'),
    (5, 'Strawberry', 'Sweet red berry'),
    (6, 'Mango', 'Exotic tropical fruit'),
    (7, 'Grape', 'Small purple or green fruit'),
    (8, 'Pineapple', 'Large tropical fruit'),
    (9, 'Watermelon', 'Large refreshing summer fruit'),
    (10, 'Kiwi', 'Small fuzzy green fruit');
INSERT INTO stores (id, name, currency, address, city, country) VALUES
    (1, 'Store 1', 'USD', '123 Main St', 'Anytown', 'USA'),
    (2, 'Store 2', 'EUR', '456 Main St', 'Paris', 'France'),
    (3, 'Store 3', 'GBP', '789 Oak Ave', 'London', 'UK'),
    (4, 'Store 4', 'JPY', '321 Cherry Ln', 'Tokyo', 'Japan'),
    (5, 'Store 5', 'CAD', '555 Maple Dr', 'Toronto', 'Canada'),
    (6, 'Store 6', 'AUD', '888 Pine St', 'Sydney', 'Australia'),
    (7, 'Store 7', 'EUR', '999 Elm Rd', 'Berlin', 'Germany'),
    (8, 'Store 8', 'MXN', '147 Birch Blvd', 'Mexico City', 'Mexico');
INSERT INTO store_fruit_prices (store_id, fruit_id, price) VALUES
    (1, 1, 1.29), (1, 2, 0.99), (1, 3, 0.59), (1, 4, 1.19), (1, 5, 3.99),
    (2, 1, 2.49), (2, 2, 1.19), (2, 3, 0.89), (2, 4, 1.79), (2, 6, 2.99),
    (3, 1, 1.49), (3, 2, 1.29), (3, 5, 3.49), (3, 7, 2.79),
    (4, 1, 189.99), (4, 3, 99.99), (4, 4, 149.99), (4, 8, 599.99),
    (5, 1, 1.79), (5, 2, 1.49), (5, 5, 4.99), (5, 9, 6.99),
    (6, 1, 2.19), (6, 6, 3.99), (6, 8, 5.49), (6, 10, 1.99),
    (7, 2, 1.39), (7, 4, 1.89), (7, 7, 2.49), (7, 9, 4.99),
    (8, 1, 25.99), (8, 3, 12.99), (8, 6, 39.99), (8, 8, 49.99);
