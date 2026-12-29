SELECT f.id, f.name, f.description, s.id, s.name, s.currency, s.address, s.city, s.country, p.price
FROM fruits f
LEFT JOIN store_fruit_prices p ON p.fruit_id = f.id
LEFT JOIN stores s ON s.id = p.store_id
WHERE f.name = $1
ORDER BY f.id, s.id
