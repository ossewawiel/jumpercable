INSERT INTO store_fruit_prices (fruit_id, store_id, price)
SELECT $1, store_id, price FROM unnest($2::bigint[], $3::numeric[]) AS new (store_id, price)
