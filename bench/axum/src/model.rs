use rust_decimal::Decimal;
use serde::{Deserialize, Serialize};
use tokio_postgres::Row;

#[derive(Serialize)]
pub struct Address {
    pub address: String,
    pub city: String,
    pub country: String,
}

#[derive(Serialize)]
pub struct Store {
    pub id: i64,
    pub name: String,
    pub currency: String,
    pub address: Address,
}

#[derive(Serialize)]
pub struct StorePrice {
    pub store: Store,
    #[serde(with = "rust_decimal::serde::float")]
    pub price: Decimal,
}

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
pub struct Fruit {
    pub id: i64,
    pub name: String,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub description: Option<String>,
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub store_prices: Vec<StorePrice>,
}

#[derive(Deserialize)]
pub struct NewFruit {
    pub name: String,
    pub description: Option<String>,
}

#[derive(Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct NewPrice {
    pub store_id: i64,
    #[serde(with = "rust_decimal::serde::float")]
    pub price: Decimal,
}

/// Turns the rows of the join into fruits. The rows of one fruit stand together.
pub fn fruits(rows: Vec<Row>) -> Vec<Fruit> {
    let mut fruits: Vec<Fruit> = Vec::new();
    for row in rows {
        let id = row.get(0);
        if fruits.last().is_none_or(|fruit| fruit.id != id) {
            let description = row.get::<_, Option<String>>(2).filter(|text| !text.is_empty());
            fruits.push(Fruit { id, name: row.get(1), description, store_prices: Vec::new() });
        }
        if let (Some(store), Some(fruit)) = (row.get::<_, Option<i64>>(3), fruits.last_mut()) {
            fruit.store_prices.push(StorePrice {
                store: Store {
                    id: store,
                    name: row.get(4),
                    currency: row.get(5),
                    address: Address { address: row.get(6), city: row.get(7), country: row.get(8) },
                },
                price: row.get(9),
            });
        }
    }
    fruits
}
