use axum::{
    extract::FromRequestParts,
    http::{header::AUTHORIZATION, request::Parts},
};
use jsonwebtoken::{Algorithm, DecodingKey, Validation, decode, errors::Result};
use serde::Deserialize;

use crate::{AppState, error::AppError, settings::Settings};

pub struct TokenCheck {
    key: DecodingKey,
    validation: Validation,
}

impl TokenCheck {
    pub fn new(settings: &Settings) -> Result<Self> {
        let mut validation = Validation::new(Algorithm::RS256);
        validation.set_required_spec_claims(&["exp", "iss", "aud"]);
        validation.set_issuer(&[&settings.token_issuer]);
        validation.set_audience(&[&settings.token_audience]);
        validation.validate_nbf = true;
        validation.leeway = 0;
        Ok(Self { key: DecodingKey::from_rsa_pem(&settings.token_public_key)?, validation })
    }
}

#[derive(Deserialize)]
struct Claims {}

/// A handler that takes this runs only for a request with a valid token.
pub struct Authorized;

impl FromRequestParts<AppState> for Authorized {
    type Rejection = AppError;

    async fn from_request_parts(parts: &mut Parts, state: &AppState) -> std::result::Result<Self, AppError> {
        let header = parts.headers.get(AUTHORIZATION).and_then(|value| value.to_str().ok());
        let token = header.and_then(|value| value.strip_prefix("Bearer ")).ok_or(AppError::Unauthorized)?;
        decode::<Claims>(token, &state.tokens.key, &state.tokens.validation).map_err(|error| {
            tracing::warn!(%error, "token refused");
            AppError::Unauthorized
        })?;
        Ok(Self)
    }
}
