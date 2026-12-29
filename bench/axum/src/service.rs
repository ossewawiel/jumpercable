use deadpool_postgres::{GenericClient, Pool};
use rust_decimal::Decimal;
use tokio_postgres::{Row, types::ToSql};
use tracing::instrument;

use crate::{
    error::AppError,
    model::{self, Fruit, NewFruit, NewPrice},
};

macro_rules! read {
    ($condition:literal) => {
        concat!(
            "SELECT f.id, f.name, f.description, s.id, s.name, s.currency, s.address, s.city, s.country, p.price ",
            "FROM fruits f LEFT JOIN store_fruit_prices p ON p.fruit_id = f.id LEFT JOIN stores s ON s.id = p.store_id ",
            $condition,
            " ORDER BY f.id, s.id"
        )
    };
}
const READ_ALL: &str = read!("");
const READ_ONE: &str = read!("WHERE f.name = $1");
const CREATE: &str = "INSERT INTO fruits (id, name, description) VALUES (nextval('fruits_seq'), $1, $2) RETURNING id";
const LOCK: &str = "SELECT id FROM fruits WHERE name = $1 FOR UPDATE";
const DELETE_PRICES: &str = "DELETE FROM store_fruit_prices WHERE fruit_id = $1";
const INSERT_PRICES: &str = "INSERT INTO store_fruit_prices (fruit_id, store_id, price) \
    SELECT $1, store_id, price FROM unnest($2::bigint[], $3::numeric[]) AS new (store_id, price)";

#[instrument(name = "query", skip_all, fields(otel.kind = "client", db.system.name = "postgresql", db.query.text = sql))]
async fn query(
    client: &impl GenericClient,
    sql: &str,
    values: &[&(dyn ToSql + Sync)],
) -> Result<Vec<Row>, tokio_postgres::Error> {
    let statement = client.prepare_cached(sql).await?;
    client.query(&statement, values).await
}

#[derive(Clone)]
pub struct FruitService {
    pool: Pool,
}

impl FruitService {
    pub fn new(pool: Pool) -> Self {
        Self { pool }
    }

    #[instrument(name = "FruitService.getAllFruits", skip_all)]
    pub async fn get_all_fruits(&self) -> Result<Vec<Fruit>, AppError> {
        Ok(model::fruits(query(&self.pool.get().await?, READ_ALL, &[]).await?))
    }

    #[instrument(name = "FruitService.getFruitByName", skip_all, fields(arg.name = name))]
    pub async fn get_fruit_by_name(&self, name: &str) -> Result<Fruit, AppError> {
        one(query(&self.pool.get().await?, READ_ONE, &[&name]).await?)
    }

    #[instrument(name = "FruitService.createFruit", skip_all, fields(arg.fruit = new.name))]
    pub async fn create_fruit(&self, new: NewFruit) -> Result<Fruit, AppError> {
        let rows = query(&self.pool.get().await?, CREATE, &[&new.name, &new.description]).await?;
        let description = new.description.filter(|text| !text.is_empty());
        Ok(Fruit { id: rows[0].get(0), name: new.name, description, store_prices: Vec::new() })
    }

    /// Replaces all prices of a fruit, or none: a transaction that is dropped rolls back.
    #[instrument(name = "FruitService.replacePrices", skip_all, fields(arg.name = name))]
    pub async fn replace_prices(&self, name: &str, prices: &[NewPrice]) -> Result<Fruit, AppError> {
        let mut client = self.pool.get().await?;
        let transaction = client.transaction().await?;
        let locked = query(&transaction, LOCK, &[&name]).await?;
        let id: i64 = locked.first().ok_or(AppError::NotFound)?.get(0);
        let (stores, amounts): (Vec<i64>, Vec<Decimal>) = prices.iter().map(|new| (new.store_id, new.price)).unzip();
        query(&transaction, DELETE_PRICES, &[&id]).await?;
        query(&transaction, INSERT_PRICES, &[&id, &stores, &amounts]).await?;
        let fruit = one(query(&transaction, READ_ONE, &[&name]).await?)?;
        transaction.commit().await?;
        Ok(fruit)
    }

    pub async fn check_database(&self) -> Result<(), AppError> {
        self.pool.get().await?.simple_query("SELECT 1").await?;
        Ok(())
    }
}

fn one(rows: Vec<Row>) -> Result<Fruit, AppError> {
    model::fruits(rows).pop().ok_or(AppError::NotFound)
}
