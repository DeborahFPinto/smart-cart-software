import { Injectable } from '@angular/core';
import { createClient, SupabaseClient } from '@supabase/supabase-js';
import { environment } from '../../environments/environment';

/** Cliente único do Supabase. As outras partes do app injetam este serviço e usam `.db`. */
@Injectable({ providedIn: 'root' })
export class SupabaseService {
  readonly db: SupabaseClient = createClient(environment.supabaseUrl, environment.supabaseKey, {
    auth: { persistSession: true, autoRefreshToken: true },
  });
}
